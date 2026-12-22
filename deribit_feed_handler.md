# Deribit feed handler design notes

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Two-stage feed configuration

Applying OKX defaults to every exchange gave an empty Deribit section the OKX
endpoint and channels. Each child assembly now selects its own configuration type.

1. `feed_handler_config` maps exchange names to `std::map<exchange, jcfg::raw_config>`.
   It preserves each JSON section and checks that every configured exchange has
   at least one matching instrument.
2. During construction, `feeds_holder` skips unsupported exchanges and requires
   at least one active feed. For each selected feed, `feed_handler_bridge` maps
   the section to `ChildTraits::feed_config`, applies defaults and validates the
   result. The bridge owns that value and exposes it through `ctx.cfg()`.

OKX defines its defaults and checks in `okx/okx_feed_config.cppm`. It validates
the heartbeat interval and channels before the WebSocket checks the endpoint.
Deribit defines its own endpoint and channels in `deribit/deribit_feed_config.cppm`.
Both use `nom::jcfg::raw_config` from `nom.json_config`.

## Live and replay

`nom.feed_handler` exports the Deribit parser and native book builder for both
paths. The file feeder selects the instrument on replay. For live data each
subscriber selects instruments from the store by exchange and subscribes to
`book`, `ticker` and `trades` topics at 100 ms by default. It caches the sole
instrument or looks up the notification's channel when several are subscribed.
A JSON-RPC error or incomplete acknowledgement fails the feed.

`config/live_feeder/live_feeder.json` remains the standalone development
config. `live_feeder_jcfg.json` imports it as `dev` without generating a third
profile. The `okx` environment inherits it unchanged. The `deribit` environment
replaces the instruments and the entire feed map. Building `live_feeder` generates
`genconfig/okx/live_feeder.json` and `genconfig/deribit/live_feeder.json`
under the build directory. All three applications use `apps/ob_printer.h`
to print the ten best levels per side.

## Open issues

- `--check-config` stops after the first stage. The view shows raw exchange
  sections, so feed defaults and exchange-specific validation are available
  only when the assembly is constructed.
- `--set` tries strings first. A raw section accepts the string, so setting
  `heartbeat_sec` to `0` this way stores `"0"` and fails typed mapping later.
  For now, set numeric intervals and channel arrays in the JSON file.
