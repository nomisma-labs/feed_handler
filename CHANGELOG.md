# Changelog

Notable changes to this repo. The format follows [Keep a Changelog][format],
and versions follow [Semantic Versioning][semver]; how to release:
[docs/kit/build.md][versioning].

## [Unreleased]

## [0.18.0] - 2027-01-02

- Use the lifecycle events from `nom.sim_core` v0.1.0 in both replay feeders.
  `nom::event::sim::started` carries `start_time` and `nom::event::sim::finished`
  carries `end_time`. The single-exchange apps print `sim::started` and
  `sim::finished`. In `sim_feeder` both events go directly to the time service,
  and only market data appears on standard output.
- Export `nom::sim::time_originator` and `nom::sim::feed_delay_channel` from
  `nom.feed_handler` for [timed replay](docs/feed_handler/feed_delay_channel.md).
- Use the simulation clock and delay channel in `sim_feeder`. The app prints
  the book at delivery time and skips the comparison with the native book,
  which may already include later updates.

## [0.17.1] - 2027-01-02

- Pin `market` v0.1.1 and link to its guides for instruments, prices and quantities.
- Update replay examples and diagrams to use the `nom::sim` types. Correct the
  sample capture path and links to the replay applications.

## [0.17.0] - 2027-01-02

- Use the standalone `market` v0.1.0 package for `nom.market`, including the
  instrument store, prices, quantities and decimal helpers. Linking
  `nom::feed_handler` still makes `nom::market` available to consumers.
- Keep `nom::ob::price`, `nom::ob::qty` and `nom::ob::fmt_decimal` as order book
  aliases. The `instrument_db` example now lives in the `market` repository.

## [0.16.0] - 2027-01-01

- Move replay types into `nom::sim`. Use `feed_handler`, `feed_handler_config`,
  `exchange_feed_handler`, `file_feeder`, `file_feeder_config`, `ob_builder` and
  `ob_validator` in that namespace. The `sim_feed_handler` and `file_feeder`
  configuration keys stay the same.
- Select replay exchanges with `nom::sim::feed_handler_traits` and
  `nom::sim::supported_feeds`. Live and simulated handlers now have independent
  defaults and assembly overrides.

## [0.15.0] - 2027-01-01

- Add `nom::sim_feed_handler` and the `sim_feeder` app for synchronous replay
  of multiple exchanges with optional pacing and a shared replay cutoff.

## [0.14.2] - 2026-12-31

- Reject `sim_ob_builder` configurations at compile time if the native order book
  builder has `emit_ob_level_updates` disabled.
- Move `live_feeder` from `apps/okx/live_feeder` to `apps/live_feeder`.
- Clarify how the feed handler processes live and replayed data and builds
  native and simulation order books.

## [0.14.1] - 2026-12-29

- Parse Coinbase UTC timestamps with zero to six fractional digits on macOS and Linux.
- Resolve ambiguous allocation functions in the order book on macOS with Clang 22.
- Use `md` v0.2.6 for macOS builds with Clang 22.
- Reorganize the feed handler and replay documentation.

## [0.14.0] - 2026-12-24

- Subscribe to Crypto.com depth updates and apply incremental changes to the
  native order book after the initial snapshot. Replay accepts both formats.
- Update the replay examples to use the December 24 captures with per-file
  statistics in each session index.

## [0.13.0] - 2026-12-24

- Native builders now emit `nom::event::start_ob_snapshot` or `nom::event::start_ob_update`
  before changing the book. Both events moved out of `nom::event::sim`. Consumers
  must handle them even when individual level notifications are disabled.
- Rename `emit_sim_ob_update_events` to `emit_ob_level_updates`. It controls only
  `nom::event::sim::ob_level_update<Side>` notifications.
- The live feed bridge sets the instrument and receive time once per logical event.

## [0.12.1] - 2026-12-24

- Use `md` v0.2.5 and forward `get_io()` through the live feed bridge.
- Separate exchange subscribers from their feed assemblies. Each subscriber owns its instrument selection and subscription logic.

## [0.12.0] - 2026-12-24

- Read the receive timestamp from `feed_recv_ts()` on the subscriber or
  `feed_handler`. Remove `recv_ts` from exchange `feed_data` and keep it on
  raw `market_data` events.
- Replace `feed_handler_context` with independent bridge contexts. A bridge
  uses `shared_native_books()` and `set_feed_context()` on the parent
  `feed_handler` to share books and publish the incoming instrument and receive time.

## [0.11.0] - 2026-12-24

- `feed_handler` provides the native instrument and books. Add `current_instrument_accessor`
  to synchronous assemblies for `current_instrument()`. The live bridge sets the event
  time on `asio_service` from the receive timestamp.
- Custom bridges use `feed_handler_context` to select the feed instrument and
  forward responses. The parent no longer looks up the child on each event.
- Expose `feed_recv_ts()` on `file_feeder` for delayed replay.

## [0.10.0] - 2026-12-24

- Move the `sim_feeder` app and `nom.sim_feed_handler` module to the simulator
  repository. Consumers of `nom::sim_feed_handler` now get that target from
  `find_package(simulator CONFIG REQUIRED)`.
- `nom.feed_handler` still provides `file_feeder`, the exchange parsers and
  order book builders. The live and single-exchange replay apps remain here.

## [0.9.0] - 2026-12-24

- Add Coinbase, Crypto.com and HTX spot and perpetual feeds to `live_feeder`,
  with a standalone replay app for each exchange. HTX uses zlib to decompress
  WebSocket messages, so source and installed builds now require zlib.
- Add the `nom.sim_feed_handler` module and `nom::sim_feed_handler` target.
  The `sim_feeder` app merges captures by receive time and routes each record
  to its exchange handler. The optional `stop_after` setting limits replay
  to a duration in minutes or hours.
  `file_feeder` remains in `nom.feed_handler` for single-exchange replay.
- Refresh the example captures and replay configurations.

## [0.8.0] - 2026-12-22

- Add `nom::feed_handler` for live OKX and Deribit spot and perpetual feeds.
  Each feed maps its own section of `feed_handler` from `nom::jcfg::raw_config`
  during assembly construction and writes to the parent order books.
- Add `deribit_feed_replay` and the Deribit book, ticker and trade pipeline shared
  by replay and live subscriptions. Rename `okx_feeder` to `okx_feed_replay`.
- Use `live_feeder_deribit.json` for Deribit spot and perpetual subscriptions.
  Both replay apps and `live_feeder` print the ten best levels per side.
- Read delivery time from `ctx.current_time()`. Order books no longer carry `ts`.
- Use `md` v0.2.3 and `json_config` v0.11.0 in source and installed builds.

## [0.7.1] - 2026-12-20

- Use `md` v0.2.2 and `json_config` v0.10.0. `instrument_db` and `okx_feeder`
  check parsed options before startup and retain only the config value after loading.

## [0.7.0] - 2026-12-18

- With `emit_sim_ob_update_events` enabled, snapshots now start with a single
  `nom::event::sim::start_ob_snapshot`. It replaces `ob_reset` followed by
  `start_ob_update`. Incremental updates still start with `start_ob_update`.
  Both sequences end with `nom::event::finish_ob_update`, even with no levels.
- Both book headers, `nom::event::ticker` and `nom::event::trade` now derive
  from `nom::distinct_event_tag`. Positional aggregate initializers for tickers
  and trades need a leading `{}` for the new base class.
- Instruments require finite, positive tick, lot and minimum order sizes.
  `instrument_store` prepares each instrument's display precision from its
  tick and lot sizes. Order books and `okx_feeder` use that precision for
  prices and quantities.

## [0.6.0] - 2026-12-17

- Applications using `file_feeder` now call `app.ctx().run_feeder()` after
  `app_start` returns and before sending `app_stop`.
- A nonempty replay emits `nom::event::sim::feed_finished` after the final record.
  Its `last_recv_ts` holds the receive time of the last record delivered, including
  when `max_events` stops replay early. `okx_feeder` prints both feed events.

## [0.5.0] - 2026-12-17

- The first notification of each parsed OKX `data` row now derives from
  `nom::distinct_event_tag`. Consumers can handle each logical event once,
  even when a message contains several rows or a book update spans many levels.

## [0.4.0] - 2026-12-17

- Feed sources now provide `ctx.feed_instrument()` for the OKX parser and native book
  builder. Simulated books and strategy consumers continue to use `ctx.current_instrument()`
  for the event being delivered.
- `file_feeder` sends `nom::event::sim::feed_started` once before the first record of a
  nonempty replay. It subtracts ten seconds from the earliest receive time and uses
  the start of that UTC hour. `okx_feeder` prints this time before the raw records.
- The feeder checks that all files selected from the index exist before replay.
  It accepts any filename and treats files ending in `.gz` as gzip streams.

## [0.3.0] - 2026-12-17

- Assemblies using `nom::ob::sim_ob_builder` must now provide `ctx.current_time()`.
  The simulation book records the time the update starts, even if the parser has
  already moved on to a later row. The native OKX book keeps the capture receive time.
- The `okx_feeder` example uses the capture receive time as its replay clock for
  simulated books, tickers and trades.

## [0.2.1] - 2026-12-16

- Use `md` v0.2.1 for source builds and installed packages, bringing in `app` v0.1.5
  and `asio_comm` v0.12.0.

## [0.1.2] - 2026-12-13

- Sync the shared kit from `cmake_template` v0.14.3 so its guides use reference-style links.
- Pin `md` v0.1.4.

## [0.1.1] - 2026-12-13

- Moved the feed handler and market module guides and design notes to
  `docs/feed_handler/`. Updated cross-references and moved link definitions
  to the end of each document for easier reading in plain text.

## [0.1.0] - 2026-12-12

- The `nom.feed_handler` module replays per-symbol captures in receive-time order.
  The optional `file_feeder.max_events` setting limits raw records across all instruments.
- The OKX feed handler builds a native order book per instrument from snapshots and depth
  updates. It publishes exchange-independent book updates, tickers, and trades.
- An optional simulation builder reconstructs a second book from the native builder's events.
  The validator compares both books level by level after each completed update.
- The `nom.market` module defines exchanges, symbols, and instruments. The `instrument_db`
  and `okx_feeder` examples demonstrate instrument configuration and OKX replay.

[format]: https://keepachangelog.com/en/1.1.0/
[semver]: https://semver.org
[versioning]: docs/kit/build.md#versioning
