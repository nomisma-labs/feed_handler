# Deribit feed handler design notes

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Two-stage feed configuration

Applying OKX defaults to every exchange gave an empty Deribit section the OKX
endpoint and channels. Each child assembly now selects its own configuration type.

1. `feed_handler_config` maps exchange names to `std::map<exchange, raw_config>`.
   It preserves each JSON section and checks that every configured exchange has
   at least one matching instrument.
2. During construction, `feeds_holder` skips unsupported exchanges and requires
   at least one active feed. For each selected feed, `feed_handler_bridge` maps
   the section to `ChildTraits::feed_config`, applies defaults and validates the
   result. The bridge owns that value and exposes it through `ctx.cfg()`.

OKX defines its defaults and checks in `okx/okx_feed_config.cppm`. It validates
the heartbeat interval and channels before the WebSocket checks the endpoint.
The live Deribit feed will supply its own configuration type. The JSON wrapper
can move to `json_config` after the refactoring is complete.

## Open issues

- `--check-config` stops after the first stage. The view shows raw exchange
  sections, so feed defaults and exchange-specific validation are available
  only when the assembly is constructed.
- `--set` tries strings first. A raw section accepts the string, so setting
  `heartbeat_sec` to `0` this way stores `"0"` and fails typed mapping later.
  For now, set numeric intervals and channel arrays in the JSON file.
