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
- Send exactly one empty header per book row before modifying the native book.
  Use `nom::event::start_ob_snapshot` for snapshots and `nom::event::start_ob_update`
  for incremental updates. Only snapshots clear both sides. The `emit_ob_level_updates`
  trait controls individual level notifications. Keep `nom::event::finish_ob_update` empty.
  Consumers read the instrument, its symbol and the updated book from the assembly context.
