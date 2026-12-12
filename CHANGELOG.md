# Changelog

Notable changes to this repo. The format follows [Keep a Changelog][format],
and versions follow [Semantic Versioning][semver]; how to release:
[docs/kit/build.md][versioning].

## [Unreleased]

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
