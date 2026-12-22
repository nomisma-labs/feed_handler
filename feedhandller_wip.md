# Feed handler journal

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Shared order-book updates

Deribit and the new feeds use the same native book builder. Each parser supplies
absolute levels, marks snapshots and incremental changes, and keeps its wire
format local. The builder accepts numeric fields or decimal text. Replay applies
the resulting events to a second book and compares both books after every update.

Coinbase perpetuals use the same JSON-RPC subscriptions and book change IDs
as Deribit. The two feeds share the subscription parser and keep sequence
state per instrument.

## Crypto.com

The first subscription reply can contain market data. Process its rows just
like subsequent updates. The depth channel delivers complete snapshots.
The subscriber delays the initial request and echoes heartbeat IDs.

## HTX

The live subscriber decompresses gzip messages with zlib, answers pings and
paces topic subscriptions. The parser receives the same JSON in replay and
live mode. Spot trades use `tradeId` because the composite ID can exceed 64 bits.
Perpetual book and trade quantities are both measured in contracts.

## Coinbase

Spot receives a full book followed by batches that can change both sides.
Match messages report the maker side. Invert it for the platform trade event.
The perpetual endpoint uses the Deribit protocol and separate instrument names.

## Replay applications

The new replay apps share configuration, raw printing and simulation context
in the apps directory. Each main keeps the assembly and startup sequence visible.
Each default config merges BTC and ETH spot and perpetual feeds from
`NOM_MD_DATA_DIR` and limits output to 20 input records. Set
`/file_feeder/max_events=null` for a full replay.

- `coinbase_feed_replay` processed all 48,506 records. The four final best
  bids and asks matched an independent reconstruction.
- `crypto_com_feed_replay` processed all 13,207 records, including the data
  in initial replies and multiple trades in a single message.
- `htx_feed_replay` processed all 80,883 records. Subscription replies and
  pings produced no book, ticker or trade events.

## Live profiles

The standalone dev config is unchanged. The generated profiles include both
markets for BTC and ETH.

- `coinbase` connects to Coinbase Exchange for spot and uses the separate
  perpetual endpoint for JSON-RPC subscriptions.
- `crypto_com` opens separate spot and perpetual subscriptions at the same endpoint.
- `htx` uses lowercase spot names and uppercase linear swap names on distinct endpoints.

The subscriber selects the sole instrument directly or looks up a short symbol
in its exchange's cache. GCC 16 needs the same constructor lookup workaround
as the other assembly nodes. It only applies during subscription setup.

Coinbase spot and Crypto.com publish quantity increments without a separate
minimum in base units in the catalogs used here. Their sample configs use
one increment for `min_ord_size`. Order entry would also need any applicable
minimum notional checks.

## Verification

- All three public profiles ran for 14 seconds and received books, tickers
  and trades for all 12 instruments.
- The local TLS test combines all six feeds and checks routing, subscription
  rejection, heartbeats and compressed frames. Replay tests compare the same
  market events encoded in each exchange's format.
