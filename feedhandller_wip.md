# Feed handler journal

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Native order books

Each exchange defines its own feed data, native events and order-book builder,
following OKX. Coinbase and Deribit apply incremental changes after a snapshot.
Crypto.com and HTX replace both sides on each depth message. Replay compares
each native book with the book rebuilt from simulation events after every update.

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
The perpetual endpoint uses the Deribit JSON-RPC protocol. The Coinbase parser
checks change IDs per instrument and emits Coinbase events for both markets.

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

## Multi-exchange simulation

`file_feeder` and `sim_feeder` share the per-symbol reader. Each owns its replay
loop. The standalone replay apps still accept `file_feeder.max_events`.

Each `sim_feed_input` registers its exchange callback through the bridge's
`parent()` context during construction. The callback stays registered for the
assembly's lifetime. At `app_start`, `sim_feeder` closes registration, checks the
routes, opens the streams and calculates the replay window. Startup fails if
all configured streams are empty.

After startup the application calls `ctx.run_feeder()` once. The feeder sends
`feed_started` just before the first delivery and `feed_finished` just after
the last.

The `sim_feeder` section maps qualified symbols directly to capture folders.
Replay begins with the first record so each book receives its initial snapshot.
The optional `stop_after` sets a duration in whole minutes or hours, such as
`5m` or `2h`. All streams share one cutoff measured from the earliest receive
timestamp, including records at the cutoff. Omit it or set it to `null` to
replay through the end of the files.

Each simulated child receives the instrument with the record and uses the same
parser, native builder and parent books as the live feed. The parent forwards
platform events to one simulation book builder and validator.

An empty object in `feed_handler` enables a branch. Each input symbol must
exist in `instruments`, and the input exchanges must match the enabled
branches. Extra instruments are allowed. Several symbols can share a folder.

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

- After separating native builders and events, full replay output matched
  byte for byte across all five exchanges and 236,042 input records.
- All three public profiles ran for 14 seconds and received books, tickers
  and trades for all 12 instruments.
- The local TLS test combines all six feeds and checks routing, subscription
  rejection, heartbeats and compressed frames. Replay tests compare the same
  market events encoded in each exchange's format.
