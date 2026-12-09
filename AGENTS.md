# AGENTS.md

<!-- repo-description:begin -->
`feed_handler` is the component-layer repository for market-data feed handlers. Its direct
Nomisma dependency is `md`, which provides the `nom.md` module and `nom::md` target.
The OKX parser uses simdjson, and order-book prices and quantities use Boost.Decimal.
<!-- repo-description:end -->

Read and follow the rules every Nomisma repo shares: @docs/kit/agents.md

Rules for this repo alone follow below.

- Define per-event parsing and order-book update logic in module interfaces so the caller can
  inline the complete data path without link-time optimization.
- Clear the active book on every snapshot. With `emit_sim_ob_update_events` enabled, send an empty
  `nom::event::sim::ob_reset` before `nom::event::sim::start_ob_update`. The start event carries the
  record's `received_at` and the row's `exchange_time`. Keep `nom::event::finish_ob_update` empty.
  Synchronous consumers read the active instrument, its symbol, and the updated book from the
  assembly context. Each book stores the receive time of its latest update in `book.ts`.
