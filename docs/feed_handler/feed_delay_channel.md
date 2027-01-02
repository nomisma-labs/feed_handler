# Timed replay

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

A captured update has two timestamps. The exchange timestamp (`orig_ts`)
says when the exchange produced the update. The receive timestamp (`recv_ts`)
says when the application could first observe it. During that interval the
native book can already contain an update that the simulated book has yet
to receive.

## Clock and delivery

[`nom::sim::time_originator`][originator] advances the simulation clock to
`orig_ts` before forwarding the first notification of a row. The parser marks
that notification with `nom::distinct_event_tag`. A late row still reaches
the native builder, but the clock never moves backwards.

[`nom::sim::feed_delay_channel`][channel] queues the resulting updates in
arrival order. A single timer tracks the receive time of the first queued
update across all instruments. Each callback delivers one trade, ticker,
or complete book update. A book update includes its header, all level
changes and the finish notification. The native builder emits those changes
when `emit_ob_level_updates` is enabled.

During a callback, `ctx.current_instrument()` identifies the delivered update
and `ctx.current_time()` gives the delivery time. The feed may already be
processing a different instrument. If a deadline is overdue, delivery takes
place at the current simulation time.

## Assembly

The CMake target `nom::feed_handler` links `nom::sim_core` publicly. A timed
replay assembly imports both `nom.feed_handler` and `nom.sim_core`.

In [sim_feeder][app] and the [multi-exchange test][replay],
`nom::sim::feed_handler` sends updates to the delay channel. For a book
update, the timer callback delivers the header and levels to
`nom::sim::ob_builder` before the observer sees the completed book.

Each exchange child of `nom::sim::feed_handler` contains a `time_originator`.
In a [single-exchange assembly][single], that node sits between the native
book builder and the parser. The delay channel supplies the current
instrument to the [simulation book builder][book].

The [synchronous replay example][sync] reads the capture's receive time
directly. It compares the native and simulated books immediately after each
update. With delayed delivery the two books can legitimately differ.

## Lifecycle

Both `nom::sim::file_feeder` and `nom::sim::feed_handler` emit the
[lifecycle events from `nom.sim_core`][core]. The time service handles
`nom::event::sim::started{start_time}` and `nom::event::sim::finished{end_time}`.
In the multi-exchange test the observer records the time on `finished`,
then forwards the event to the time service for final delivery.

The feeder subtracts ten seconds from the first receive timestamp and
rounds down to the start of the UTC hour. A timed replay needs that start to
fall after the Unix epoch. The end time is the last delivered record's
receive timestamp, including when a replay limit stops input early.

For example, a trade produced 10 ms into the run and received at 12 ms stays
queued when the clock reaches 12 ms. A row at 14 ms releases the trade at
12 ms before the native builder processes the new row. If replay ends at
12 ms instead, the finish event releases the trade at 12 ms and leaves
timers beyond the cutoff armed.

[originator]: ../../src/feed_handler/sim/time_originator.cppm
[channel]: ../../src/feed_handler/sim/feed_delay_channel.cppm
[replay]: ../../tests/unit/feed_delay_channel/replay_test.cxx
[single]: ../../tests/unit/feed_delay_channel/feed_delay_channel_test.cxx
[book]: sim_ob_builder.md
[app]: ../../apps/sim_feeder/README.md#replay-assembly
[sync]: ../../apps/okx/okx_feed_replay/README.md
[core]: https://github.com/nomisma-labs/sim_core/blob/v0.1.0/docs/sim_core/README.md#simulation-lifecycle
