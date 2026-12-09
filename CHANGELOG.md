# Changelog

Notable changes to this repo. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and versions follow [Semantic Versioning](https://semver.org); how to release:
[docs/kit/build.md](docs/kit/build.md#versioning).

## [Unreleased]

- Limit file replay across all instruments with the optional `file_feeder.max_events` setting.
- Decode public OKX depth, ticker, and trade messages in `nom::okx::feed_parser` and maintain a
  pooled, intrusive order book per instrument in `nom::okx::ob_builder`. The builder emits
  exchange-independent book updates. Both nodes run in `okx_feeder`.
- Use `md` v0.1.3, which supplies `app` v0.1.3 and `asio_comm` v0.11.3.
