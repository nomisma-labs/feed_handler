# `nom::ob::sim_ob_builder`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

Maintains a second order book for each configured instrument from exchange-independent level
updates. The producer supplies the numeric price and quantity needed to reconstruct both sides.

## Configuration

The node has no JSON settings. It constructs its own vector of books from `ctx.instruments()`,
including instruments without a replay stream. With the OKX native builder, enable
`emit_sim_ob_update_events` in the assembly's `custom_traits`. Place the simulation builder
before the native builder in the assembly declaration so it receives the native responses.
[Native builder configuration][config]

## Exposed context

`ctx.curr_sim_ob()` returns the active instrument's book as a `const nom::ob::order_book&`.
A downstream consumer handles `nom::event::finish_ob_update` and reads `book.bids`,
`book.asks`, and `book.ts` there. `ctx.get_sim_ob(id)` looks up any configured instrument's
book by its store-issued ID. Both accessors refer to live state that later updates can change.

## Emitted events

None. The producer emits `nom::event::finish_ob_update`. The relay delivers it to the next
matching handler after the simulation builder has applied the row. Platform tickers and trades
likewise go directly to their consumers.

## Processed events

The three inputs belong to `nom::event::sim`. The producer keeps the same instrument selected
throughout a batch. Level prices and quantities use `nom::ob::price` and `nom::ob::qty`,
both Boost.Decimal `decimal_fast64_t` values in market units.

| Response | Effect on the simulation book |
| --- | --- |
| `ob_reset` | Clears both sides for `ctx.current_instrument()`. A replacement snapshot starts with this single event. |
| `start_ob_update` | Selects that instrument's book for the batch and resets both side cursors. Carries `received_at` and `exchange_time`. The book stores `received_at` in `book.ts`. |
| `ob_level_update<Side>` | Applies one numeric `price` and absolute resting `qty` to the side named by the event type. Zero removes the price if present. |

## Internal logic

After a snapshot reset, `start_ob_update` selects the book to repopulate. An incremental row
begins directly with `start_ob_update`. Levels use the selected book until the next batch.
An empty batch still advances its receive time. Each side maintains a cursor over prices, ordered
from best to worst. A positive quantity inserts or updates one level in place, so applying the
same price and quantity twice leaves the same resting quantity.

An assembly can place `nom::ob::sim_ob_validator` after this builder in response order. On
each `finish_ob_update`, the validator compares the symbol, receive time, and every bid and ask
with the native book. It forwards the finish on a match and stops replay on the first mismatch.
[Validator implementation][validator]

[Feed handler module][feed] · [Simulation builder][builder] · [Update event types][events]

[config]: ../okx/okx_ob_builder.md#configuration
[validator]: sim_ob_validator.cppm
[feed]: ../../../docs/feed_handler/README.md
[builder]: sim_ob_builder.cppm
[events]: ob_events.cppm
