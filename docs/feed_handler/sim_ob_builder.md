# `nom::sim::ob_builder`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

The node uses exchange-independent level updates to maintain a [simulation order book][sim_ob] for
each configured instrument.

## Configuration

The node has no JSON settings. It constructs its own vector of books from `ctx.instruments()`,
including instruments without a replay stream.
To build the Sim OB, you must set `emit_ob_level_updates = true` in the assembly's
`custom_traits`. This enables the [native OB builder][okx_ob_builder] to generate OB level events.

## Exposed context

`ctx.curr_sim_ob()` returns the book for `ctx.current_instrument()` as a `const nom::ob::order_book&`.
The `nom::event::finish_ob_update` event signals that construction of the Sim OB is complete.
Client nodes can then read `book.bids` and `book.asks` from that book
and the delivery time from `ctx.current_time()`. `ctx.get_sim_ob(id)` looks up another
book by its store-issued ID. Later updates can change the books returned by either accessor.

## Printing a book

`out << book` prints the symbol, spread and top levels on each side. The stream
operator uses the format prepared by `instrument_store` for the spread and both
sides. A tick size of `0.25` and a lot size of `0.001` give levels such as `15.00:2.500`.
Stream precision and numeric flags are preserved.

For a custom layout, use `nom::ob::fmt_decimal`, the [order book alias][types]
for `nom::fmt_decimal`.

```cpp
const auto& format = book.instr_ptr->format;
out << nom::ob::fmt_decimal{level.price, format.price_places} << ':'
    << nom::ob::fmt_decimal{level.qty, format.qty_places};
```

A standalone `nom::ob::level` prints in fixed notation without padding.

## Emitted events

None. The original native OB builder emits `nom::event::finish_ob_update`. The event
passes through the Sim OB builder because the builder does not handle it. When both
builders participate in the same synchronous event delivery flow, this event signals
that updates to both the native OB and the Sim OB are complete. Platform ticker and
trade events likewise go directly to their consumers.

## Processed events

The event producer (e.g., the native OB builder) keeps the same instrument selected
throughout a batch. Level prices and quantities use `nom::ob::price` and `nom::ob::qty`,
respectively. These [order book types][types] currently alias `nom::price` and
`nom::qty` from [nom.market][market].

| Response | Effect on the simulation book |
| --- | --- |
| `nom::event::start_ob_snapshot` | Starts a snapshot and clears all existing bids and asks. |
| `nom::event::start_ob_update` | Starts an incremental update and retains existing levels. |
| `nom::event::sim::ob_level_update<Side>` | Applies one numeric `price` and absolute `qty` to the side named by the event type. Zero removes the price if present. |

You can view the native OB builder as a primary source of updates for the Sim OB.
In the simulator and backtester, however, we use another property of the Sim OB
that allows us to save and replay OB update events for different purposes. For example,
we can replay events from a rolling delay buffer to simulate [MD latency][md_latency].
We can also make OB event processing more efficient by saving the native OB builder's
output and replaying it multiple times.

## Internal logic

Each row starts with one empty header event (`start_ob_snapshot` or `start_ob_update`). Both headers select the book for `ctx.current_instrument()`
and initialize both side iterators. Only a snapshot clears the book. An empty snapshot therefore
leaves both sides empty, while an empty incremental row preserves the entire book.

Each side maintains an iterator over price levels ordered from best to worst. A positive quantity
inserts or updates one level in place, so applying the same price and quantity twice leaves
the same quantity. This is a variant of the two-way merge algorithm for sorted lists.

In [synchronous replay][example], both builders finish the same row before the validator
runs. In the example, [nom::sim::ob_validator][validator] compares the symbol and all
bid and ask levels with those of the native book on each `finish_ob_update`.

[Feed handler module][feed] · [Simulation builder][builder] · [Update event types][events]

[sim_ob]: README.md#simulation-order-book
[okx_ob_builder]: okx_ob_builder.md
[md_latency]: https://github.com/nomisma-labs/simulator/blob/master/docs/simulator/md_delay_channel.md
[example]: ../../apps/okx/okx_feed_replay/README.md
[validator]: ../../src/feed_handler/ob/sim/sim_ob_validator.cppm
[feed]: README.md
[builder]: ../../src/feed_handler/ob/sim/sim_ob_builder.cppm
[events]: ../../src/feed_handler/ob_events.cppm
[types]: ../../src/feed_handler/ob/types.cppm
[market]: https://github.com/nomisma-labs/market/blob/master/docs/market/README.md

<!-- Reviewed and approved -->
