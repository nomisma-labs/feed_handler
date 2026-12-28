# `nom::file_feeder`

<!-- SPDX-FileCopyrightText: 2026 Alexey Tkachenko -->
<!-- SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0 -->

## Purpose

Replays symbol-split market-data captures as one stream ordered by capture receive time.
Each record reaches the assembly with its original payload and its source instrument selected.

## Configuration

The `file_feeder` object maps qualified symbols from `instruments` to split capture folders.
At least one mapping is required. Several symbols may share a folder. In this example,
`json_config` resolves the data directory from the `NOM_MD_DATA_DIR` environment variable.

```json
{
  "file_feeder": {
    "okx_spot.BTC-USDT": "{jcfg:run-var NOM_MD_DATA_DIR}/okx-spot-20261208-013645-781",
    "max_events": 6
  }
}
```

`max_events` counts raw records across all streams. One snapshot counts once regardless of
its depth. Omitting the field or setting it to `null` replays every record. Zero skips opening
the indexes and data files.

The [Coinbase][coinbase], [Crypto.com][crypto] and [HTX][htx] examples each
merge BTC and ETH spot and perpetual captures from `NOM_MD_DATA_DIR`. By
default, each example reads 20 records in total across the four streams.
Append `--set /file_feeder/max_events=null` to replay the full captures.
On each `finish_ob_update`, the validator compares every level of the
[simulation book][simulation] with the native book.

[Run the OKX replay example][example] · [Replay tests][tests]

## Exposed context

`ctx.run_feeder()` opens the configured streams and replays them synchronously. Call it
after all startup handlers have returned and before stopping the application.

```cpp
app.request(nom::event::app_start{});
app.ctx().run_feeder();
app.request(nom::event::app_stop{});
```

`ctx.feed_instrument()` returns a read-only `nom::instrument_ptr`. Use
`ctx.feed_instrument()->symbol` or `ctx.feed_instrument()->id` to identify the source of
the record and all events derived from it synchronously. Before the first record, the handle
refers to `instrument::invalid`. During delivery, `ctx.feed_recv_ts()` gives the
record's receive timestamp to nodes that handle the parsed events.

## Emitted events

Before the first record, the feeder sends one `nom::event::sim::feed_started` response.
It subtracts ten seconds from the earliest queued `recv_ts` and sets `start_time` to the start
of that UTC hour. This allows for feed latency without parsing exchange timestamps.
If all streams are empty or `max_events` is zero, the feeder sends no events.

The feeder then sends one `nom::event::market_data` response per record.
Its `recv_ts` is a `nom::clock::time_point`.
Its `payload` is a `std::string_view` into the stream's line buffer. Copy the payload inside
the callback if it must outlive delivery.

After the last record's handlers return, the feeder sends one `nom::event::sim::feed_finished`
response. Its `last_recv_ts` is the receive time of the last record delivered, including when
`max_events` ends replay early. If an error interrupts replay, the exception propagates
without a finish event.

## Processed events

None. The application controls when replay begins through `ctx.run_feeder()`.

## Internal logic

### Capture input

Split a multi-symbol capture before replay. The feeder resolves each configured symbol
once and uses that instrument for every record in its stream, regardless of IDs in
the payload. It selects that instrument's files from `meta/index.json` in
index order. For `okx_spot.BTC-USDT`, the exchange instrument name in the index is `BTC-USDT`.
Before replay, the feeder checks that every selected file exists in the capture folder.
It opens each file when needed. `read_fstream` decompresses files whose names end in `.gz`
and reads all others as plain text.

The recorded receive timestamp supplies `recv_ts`. Captured acknowledgements count toward
`max_events` like any other record.

The `md` writer defines the record encoding and session layout. The `md_capture` splitter
produces the per-symbol files and updated index that the feeder reads.
[Text record format][format] · [Session layout][storage] · [OKX session splitting][capture]

### Replay order

The feeder buffers one record per nonempty stream. A priority queue selects the earliest
`recv_ts`, breaking ties by the lower instrument ID. It sets the feed instrument,
delivers the record, then refills only that stream if replay will continue. Records within
one symbol retain their file order. A malformed timestamp or a timestamp that goes backwards
within a symbol, including across files, stops replay with an error.

[Feed handler module][feed] · [Replay loop][loop] · [Capture index reader][index]

[example]: ../../apps/okx/okx_feed_replay/README.md#run-the-sample-captures
[coinbase]: ../../apps/coinbase/coinbase_feed_replay/config/coinbase_feed_replay.json
[crypto]: ../../apps/crypto_com/crypto_com_feed_replay/config/crypto_com_feed_replay.json
[htx]: ../../apps/htx/htx_feed_replay/config/htx_feed_replay.json
[simulation]: sim_ob_builder.md#internal-logic
[tests]: ../../tests/integration/market_replay_test.py
[format]: https://github.com/nomisma-labs/md/blob/master/docs/md/md_logger.md#text-and-file-handling
[storage]: https://github.com/nomisma-labs/md/blob/master/docs/md/md_session_store.md#session-metadata-and-processing
[capture]: https://github.com/nomisma-labs/md_capture/blob/master/apps/okx/okx_md_capture/md_capture_policy.md#splitting-a-completed-session
[feed]: README.md
[loop]: ../../src/feed_handler/sim/file_feeder.cppm
[index]: ../../src/feed_handler/detail/file_feed_stream.cpp
