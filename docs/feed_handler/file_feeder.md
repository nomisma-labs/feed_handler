# `nom::file_feeder`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

The [file feeder replays][file_feeder] symbol-split market-data captures as one stream ordered by
capture receive time. Each record reaches the assembly with its original payload
and its source instrument selected.

## Configuration

The `file_feeder` object maps qualified symbols from `instruments` to symbol-split MD capture folders.
Several symbols may share a folder. In the [OKX example][example] config uses environment variable `NOM_MD_DATA_DIR`
to resolve the path to sample data folder.

```json
{
  "file_feeder": {
    "okx_spot.BTC-USDT": "{jcfg:run-var NOM_MD_DATA_DIR}/okx-spot-20261208-013645-781",
    "max_events": 6
  }
}
```

`max_events` counts raw records across all streams. Each snapshot counts as one record,
regardless of its depth. Omitting the field or setting it to `null` replays every record.
If the value is zero, the feeder skips opening the indexes and data files.

The examples for [Coinbase][coinbase], [Crypto.com][crypto], and [HTX][htx] follow the same
workflow. Each example reads the captured data and builds the native OB and the Sim OB.
The validator then compares every level of the [simulation book][sim_ob] with the
corresponding level of the native book.

[Run the OKX replay example][example]

## Exposed context

`ctx.run_feeder()` opens the configured streams and replays them synchronously. You should
call it after starting the app assembly with the `app_start` event.

```cpp
app.request(nom::event::app_start{});
app.ctx().run_feeder();
app.request(nom::event::app_stop{});
```

`ctx.feed_instrument()` exposes information about the current instrument.
During delivery, `ctx.feed_recv_ts()` gives the record's receive timestamp
to nodes that handle the parsed events.

## Emitted events

Before the first record, the feeder sends one `nom::event::sim::feed_started` response.
It subtracts ten seconds from the earliest queued `recv_ts` and sets `start_time` to the
start of that UTC hour. This allows for feed latency without parsing exchange timestamps,
so the `feed_started` event occurs before any possible simulated timestamp.
If all streams are empty or `max_events` is zero, the feeder sends no events.

The feeder then sends one `nom::event::market_data` response per record.

After the last record's handlers return, the feeder sends one
`nom::event::sim::feed_finished` response. Its `last_recv_ts` is the receive time of
the last record delivered, including when `max_events` ends replay early.

## Processed events

None. The application controls when replay begins through `ctx.run_feeder()`.

## Internal logic

### Capture input

The feeder resolves each configured symbol once and uses that instrument for every record
in its stream, regardless of any IDs in the payload. It selects that instrument's files from
`meta/index.json` in index order. For `okx_spot.BTC-USDT`, the exchange instrument name
in the index is `BTC-USDT`. Before replay, the feeder checks that every selected file
exists in the capture folder. It opens each file when needed. `read_fstream` decompresses
files whose names end in `.gz` and reads all others as plain text.

The recorded receive timestamp supplies `recv_ts`.

The `md` writer defines the record encoding and session layout. The `md_capture` splitter
produces the per-symbol files and updated index that the feeder reads.

[Text record format][format] · [Session layout][storage] · [OKX session splitting][capture]

### Replay order

The feeder buffers one record per nonempty stream. A priority queue selects the earliest
`recv_ts`, breaking ties in favor of the lower instrument ID. The feeder sets the feed
instrument, delivers the record, and then refills only that stream if replay will continue.
Records within one symbol retain their file order. A malformed timestamp or a timestamp
that goes backwards within a symbol, including across files, stops replay with an error.

[Feed handler module][feed] · [Replay loop][file_feeder] · [Capture index reader][index]

[example]: ../../apps/okx/okx_feed_replay/README.md
[coinbase]: ../../apps/coinbase/coinbase_feed_replay/README.md
[crypto]: ../../apps/crypto_com/crypto_com_feed_replay/README.md
[htx]: ../../apps/htx/htx_feed_replay/README.md
[sim_ob]: README.md#simulation-order-book
[simulation]: sim_ob_builder.md#internal-logic
[tests]: ../../tests/integration/market_replay_test.py
[format]: https://github.com/nomisma-labs/md/blob/master/docs/md/md_logger.md#text-and-file-handling
[storage]: https://github.com/nomisma-labs/md/blob/master/docs/md/md_session_store.md#session-metadata-and-processing
[capture]: https://github.com/nomisma-labs/md_capture/blob/master/apps/okx/okx_md_capture/md_capture_policy.md#splitting-a-completed-session
[feed]: README.md
[file_feeder]: ../../src/feed_handler/sim/file_feeder.cppm
[index]: ../../src/feed_handler/detail/file_feed_stream.cpp

<!-- Reviewed and approved -->