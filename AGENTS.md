# AGENTS.md

<!-- repo-description:begin -->
`feed_handler` is the component-layer repository for market-data feed handlers. It uses
`nom.md` for raw market data and `nom.market` for instruments, prices and quantities.
Timed replay uses the lifecycle events, time service and timers from `nom.sim_core`.
The OKX parser uses simdjson. Keep order book code on the `nom::ob::price`, `nom::ob::qty`
and `nom::ob::fmt_decimal` aliases so the book representation can evolve independently.
<!-- repo-description:end -->

Read and follow the rules every Nomisma repo shares: @docs/kit/agents.md

Rules for this repo alone follow below.

- Define per-event parsing and order-book update logic in module interfaces so the caller can
  inline the complete data path without link-time optimization.
- Send exactly one empty header per book row before modifying the native book.
  Use `nom::event::start_ob_snapshot` for snapshots and `nom::event::start_ob_update`
  for incremental updates. Only snapshots clear both sides. The `emit_ob_level_updates`
  trait controls individual level notifications. Keep `nom::event::finish_ob_update` empty.
  Consumers read the instrument, its symbol and the updated book from the assembly context.
