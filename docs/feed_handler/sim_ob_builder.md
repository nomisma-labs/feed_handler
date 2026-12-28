# `nom::ob::sim_ob_builder`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

Maintains a second order book for each configured instrument from exchange-independent level
updates. The producer supplies the numeric price and quantity needed to reconstruct both sides.

## Configuration

The node has no JSON settings. It constructs its own vector of books from `ctx.instruments()`,
including instruments without a replay stream.
With the OKX native builder, enable
`emit_ob_level_updates` in the assembly's `custom_traits`. Place the simulation builder
before the native builder in the assembly declaration so it receives the native responses.
[Native builder configuration][config]

## Exposed context

`ctx.curr_sim_ob()` returns the book for `ctx.current_instrument()` as a `const nom::ob::order_book&`.
During `nom::event::finish_ob_update`, read `book.bids` and `book.asks` from that book
and the delivery time from `ctx.current_time()`. `ctx.get_sim_ob(id)` looks up another
book by its store-issued ID. Later updates can change the books returned by either accessor.

## Printing a book

`out << book` prints the symbol, spread and top levels on each side. The stream
operator uses the format prepared by `instrument_store` for the spread and both
sides. A tick of `0.25` and a lot of `0.001` give levels such as `15.00:2.500`.
Stream precision and numeric flags are preserved.

For a custom layout, use the same formatter for each level.

```cpp
const auto& format = book.instr_ptr->format;
out << nom::ob::fmt_decimal{level.price, format.price_places} << ':'
    << nom::ob::fmt_decimal{level.qty, format.qty_places};
```

A standalone `nom::ob::level` prints in fixed notation without padding.

## Emitted events

None. The producer emits `nom::event::finish_ob_update`. The relay delivers it to the next
matching handler after the simulation builder has applied the row. Platform tickers and trades
likewise go directly to their consumers.

## Processed events

The inputs below are relative to `nom::event`. The producer keeps the same instrument selected
throughout a batch. Level prices and quantities use `nom::ob::price` and `nom::ob::qty`,
both Boost.Decimal `decimal_fast64_t` values in market units.

| Response | Effect on the simulation book |
| --- | --- |
| `start_ob_snapshot` | Starts a snapshot and clears all existing bids and asks. |
| `start_ob_update` | Starts an incremental update and retains existing levels. |
| `sim::ob_level_update<Side>` | Applies one numeric `price` and absolute resting `qty` to the side named by the event type. Zero removes the price if present. |

## Internal logic

Each row starts with one empty header. Both headers select the book for `ctx.current_instrument()`
and initialize both side cursors. Only a snapshot clears the book. An empty snapshot therefore
leaves both sides empty, while an empty incremental row preserves the entire book.

Each side maintains a cursor over prices, ordered from best to worst. A positive quantity
inserts or updates one level in place, so applying the same price and quantity twice leaves
the same resting quantity.

In [synchronous replay][example], both builders finish the same row before the validator
runs. On each `finish_ob_update`, `nom::ob::sim_ob_validator` compares the symbol and all
bid and ask levels with the native book. With delayed delivery the native book may already
include updates that the strategy has yet to receive.
[Validator implementation][validator]

[Feed handler module][feed] · [Simulation builder][builder] · [Update event types][events]

[config]: okx_ob_builder.md#configuration
[example]: ../../apps/okx/okx_feed_replay/README.md
[validator]: ../../src/feed_handler/ob/sim/sim_ob_validator.cppm
[feed]: README.md
[builder]: ../../src/feed_handler/ob/sim/sim_ob_builder.cppm
[events]: ../../src/feed_handler/ob_events.cppm
