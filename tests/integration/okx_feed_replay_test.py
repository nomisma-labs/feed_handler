# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

import gzip
import json
import subprocess
import sys
import tempfile
from datetime import datetime, timedelta, timezone
from decimal import Decimal
from pathlib import Path


def okx_message(channel, rows, *, inst_id="BTC-USDT", **fields):
    return json.dumps({"arg": {"channel": channel, "instId": inst_id}, **fields, "data": rows})


def utc_timestamp(microseconds):
    received_at = datetime(1970, 1, 1, tzinfo=timezone.utc) + timedelta(microseconds=microseconds)
    return received_at.strftime("%Y-%m-%d %H:%M:%S.%fZ")


def expected_finish(last_recv_ts):
    return f"{last_recv_ts} feed_finished {utc_timestamp(last_recv_ts)}"


def expected_book(received_at, symbol, spread, *, asks, bids, price_places=1, size_places=8):
    def side_rows(levels):
        return [
            (f"{Decimal(price):.{price_places}f}", f"{Decimal(size):.{size_places}f}") for price, size in levels
        ] or [("-", "-")]

    rows = [("Ask price", "Size"), *side_rows(asks), ("Bid price", "Size"), *side_rows(bids)]
    if spread != "none":
        spread = f"{Decimal(spread):.{price_places}f}"
    return [
        f"{utc_timestamp(received_at)} {symbol} finish_ob_update {received_at} spread:{spread}",
        *(f"{price:>24} | {size:>24}" for price, size in rows),
    ]


def check_replay(binary, session):
    btc = "okx_spot.BTC-USDT"
    eth = "okx_spot.ETH-USDT"
    config = {
        "instruments": [
            {"symbol": eth, "tick_size": 0.25, "lot_size": 1, "min_ord_size": 1},
            {"symbol": btc, "tick_size": 0.1, "lot_size": 1e-8, "min_ord_size": 1e-5},
        ],
        "file_feeder": {symbol: str(session) for symbol in (btc, eth)},
    }
    config_file = session / "okx_feed_replay.json"
    command = [binary, "--config", str(config_file)]

    # A zero limit finishes before the feeder opens any capture index.
    config_file.write_text(json.dumps({**config, "file_feeder": {**config["file_feeder"], "max_events": 0}}))
    result = subprocess.run(command, capture_output=True, text=True, check=True)
    assert result.stdout == "", result.stdout

    # A shared session with two BTC hours, both compression modes and an unselected symbol.
    files = [
        {"symbol": "BTC-USDT", "path": "BTC-USDT-20261208-01.jsonl.gz"},
        {"symbol": "ETH-USDT", "path": "ETH-USDT-20261208-01"},
        {"symbol": "LTC-USDT", "path": "LTC-USDT-20261208-01.dat"},
        {"symbol": "BTC-USDT", "path": "BTC-USDT-20261208-02.dat"},
    ]
    (session / "meta").mkdir()
    (session / "meta/index.json").write_text(json.dumps({"files": files}))
    with gzip.open(session / files[0]["path"], "wt") as output:
        output.write('10 {"event":"subscribe","seq": 1}\n10 {"event":"subscribe","seq": 2}\n')
    eth_snapshot = okx_message(
        "books", [{"ts": "1", "asks": [["15.25", "4"]], "bids": [["15", "2"]]}], inst_id="ETH-USDT", action="snapshot"
    )
    (session / files[1]["path"]).write_text(
        '5 {"event":"subscribe"}\n10 {"event":"subscribe","seq": 1}\n' + f"20 {eth_snapshot}\n"
    )
    # Leave the unselected LTC file absent. A missing second BTC file must fail before replay,
    # even when the record limit would stop the feeder in the first file.
    last_file = session / files[3]["path"]
    config_file.write_text(json.dumps({**config, "file_feeder": {**config["file_feeder"], "max_events": 1}}))
    result = subprocess.run(command, capture_output=True, text=True)
    assert result.returncode != 0 and last_file.name in result.stderr and not result.stdout, result

    config_file.write_text(json.dumps(config))
    snapshot = okx_message(
        "books",
        [{"ts": "1", "bids": [["100.00", "2.00"], ["99", "1"]], "asks": [["101", "4"], ["102", "2.153e-05"]]}],
        action="snapshot",
    )
    depth = okx_message(
        "books",
        [
            {"ts": "2", "bids": [["100", "0"]], "asks": [["101", "3"]]},
            {"ts": "3", "bids": [["98", "5"]], "asks": [["101", "2"]]},
        ],
        action="update",
    )
    ticker_row = {"ts": "3", "bidPx": "99.12345678", "bidSz": "2", "askPx": "101", "askSz": "3"}
    ticker = okx_message("tickers", [ticker_row])
    trades = okx_message(
        "trades",
        [
            {"ts": "4", "tradeId": "41", "side": "buy", "px": "100", "sz": "2"},
            # The BTC capture file determines the symbol for this trade.
            {"ts": "5", "instId": "ETH-USDT", "tradeId": "42", "side": "sell", "px": "99", "sz": "1"},
        ],
    )
    last_file.write_text(f"30 {snapshot}\n31 {depth}\n32 {ticker}\n33 {trades}\n")

    result = subprocess.run(command, capture_output=True, text=True, check=True)
    full_output = result.stdout.splitlines()
    # The first record is 5 us after the Unix epoch. The ten-second margin crosses midnight.
    assert full_output == [
        "-3600000000 feed_started 1969-12-31 23:00:00.000000Z",
        f'5 {eth} {{"event":"subscribe"}}',
        f'10 {eth} {{"event":"subscribe","seq": 1}}',
        f'10 {btc} {{"event":"subscribe","seq": 1}}',
        f'10 {btc} {{"event":"subscribe","seq": 2}}',
        f"20 {eth} {eth_snapshot}",
        *expected_book(20, eth, "0.25", asks=[("15.25", 4)], bids=[(15, 2)], price_places=2, size_places=0),
        f"30 {btc} {snapshot}",
        *expected_book(30, btc, 1, asks=[(102, "0.00002153"), (101, 4)], bids=[(100, 2), (99, 1)]),
        f"31 {btc} {depth}",
        *expected_book(31, btc, 2, asks=[(102, "0.00002153"), (101, 3)], bids=[(99, 1)]),
        *expected_book(31, btc, 2, asks=[(102, "0.00002153"), (101, 2)], bids=[(99, 1), (98, 5)]),
        f"32 {btc} {ticker}",
        f"{utc_timestamp(32)} {btc} ticker 32 bid=99.12345678:2 ask=101:3",
        f"33 {btc} {trades}",
        f"{utc_timestamp(33)} {btc} trade 33 id=41 side=buy level=100:2",
        f"{utc_timestamp(33)} {btc} trade 33 id=42 side=sell level=99:1",
        expected_finish(33),
    ], result.stdout

    config["file_feeder"]["max_events"] = None
    config_file.write_text(json.dumps(config))
    limited = [*command, "--set"]
    result = subprocess.run([*limited, "/file_feeder/max_events=10"], capture_output=True, text=True, check=True)
    assert result.stdout.splitlines() == full_output, result.stdout

    # Stop in a timestamp tie, or after both rows of the seventh message. Refilling after it would fail.
    last_file.write_text(f"30 {snapshot}\n31 {depth}\ninvalid timestamp\n")
    for limit, end, last_recv_ts in ((3, 4, 10), (7, full_output.index(f"32 {btc} {ticker}"), 31)):
        result = subprocess.run([*limited, f"/file_feeder/max_events={limit}"], capture_output=True, text=True, check=True)
        assert result.stdout.splitlines() == [*full_output[:end], expected_finish(last_recv_ts)], result.stdout

    mixed = okx_message(
        "books", [{"ts": "6", "bids": [["99", "7"], ["100"], ["98", "bad"], ["97", "2"]], "asks": []}],
        action="update",
    )
    last_file.write_text(f"30 {snapshot}\n31 {mixed}\n")
    result = subprocess.run(command, capture_output=True, text=True, check=True)
    lines = result.stdout.splitlines()
    errors = [line for line in lines if " ERROR " in line]
    assert len(errors) == 2 and all("BTC-USDT" in line for line in errors), result.stdout
    book = expected_book(31, btc, 1, asks=[(102, "0.00002153"), (101, 4)], bids=[(100, 2), (99, 7), (97, 2)])
    assert lines[-len(book) - 1:] == [*book, expected_finish(31)], result.stdout

    # Each side has eleven levels. Removing the best bid brings the eleventh into view.
    config["instruments"][1]["lot_size"] = 1e-18
    config_file.write_text(json.dumps(config))
    levels = [[str(price), "0.1234567890123456"] for price in range(101, 112)]
    bids = levels[::-1]
    one_sided = okx_message("books", [
        {"ts": "7", "asks": levels, "bids": []},
        {"ts": "8", "asks": [], "bids": levels},
    ], action="snapshot")
    remove_best_bid = okx_message("books", [{"ts": "9", "asks": [], "bids": [["111", "0"]]}], action="update")
    midnight_utc = 1_796_774_400_000_000  # 2026-12-09 00:00:00 UTC
    last_file.write_text(f"{midnight_utc - 1} {one_sided}\n{midnight_utc} {remove_best_bid}\n")
    result = subprocess.run(command, capture_output=True, text=True, check=True)
    lines = result.stdout.splitlines()
    assert lines[lines.index(f"{midnight_utc - 1} {btc} {one_sided}") + 1:] == [
        *expected_book(midnight_utc - 1, btc, "none", asks=reversed(levels[:10]), bids=[], size_places=18),
        *expected_book(midnight_utc - 1, btc, "none", asks=[], bids=bids[:10], size_places=18),
        f"{midnight_utc} {btc} {remove_best_bid}",
        *expected_book(midnight_utc, btc, "none", asks=[], bids=bids[1:], size_places=18),
        expected_finish(midnight_utc),
    ], result.stdout

    incomplete = [{**ticker_row, field: ""} for field in ("bidPx", "bidSz", "askPx", "askSz")]
    last_trade_only = {"ts": "7", "bidPx": "", "bidSz": "", "askPx": "", "askSz": "", "last": "100", "lastSz": "1"}
    tickers = okx_message("tickers", [*incomplete, last_trade_only, {**ticker_row, "ts": "8"}])
    last_file.write_text(f"32 {tickers}\n")
    result = subprocess.run(command, capture_output=True, text=True, check=True)
    lines = result.stdout.splitlines()
    assert sum(" ERROR " in line and "invalid ticker" in line for line in lines) == len(incomplete) + 1, result.stdout
    assert [line for line in lines if f" {btc} ticker " in line] == [
        f"{utc_timestamp(32)} {btc} ticker 32 bid=99.12345678:2 ask=101:3"
    ], result.stdout

    for invalid_record in ('9 {"seq": 5}\n', '30x {"seq": 5}\n'):
        last_file.write_text(invalid_record)
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode != 0 and last_file.name in result.stderr, result
        assert "feed_finished" not in result.stdout, result.stdout

    # The assembly selects the parser independently of the configured exchange.
    symbol = "coinbase_spot.BTC-USDT"
    log_file = session / "okx_feed_replay.log"
    routed_config = {
        "log": {"level": "error", "file": {"path": str(log_file)}},
        "instruments": [{"symbol": symbol, "tick_size": 0.1, "lot_size": 1, "min_ord_size": 1}],
        "file_feeder": {symbol: str(session)},
    }
    config_file.write_text(json.dumps(routed_config))
    subprocess.run([*command, "--check-config"], capture_output=True, check=True)
    assert not log_file.exists()
    last_file.write_text('30 pong\n31 {"type":"ticker"}\n' + f"32 {trades}\n")
    result = subprocess.run(command, capture_output=True, text=True, check=True)
    lines = result.stdout.splitlines()
    errors = log_file.read_text().splitlines()
    assert len(errors) == 2 and "invalid JSON" in errors[0] and "arg.channel" in errors[1], errors
    assert all(" ERROR " not in line for line in lines), result.stdout
    assert f"{utc_timestamp(32)} {symbol} trade 32 id=41 side=buy level=100:2" in lines, result.stdout

    result = subprocess.run([*command, "--set", "/log/level=always"], capture_output=True, text=True, check=True)
    assert result.stdout.splitlines() == lines, result.stdout
    assert log_file.read_text().splitlines() == errors

    result = subprocess.run(
        [*command, "--check-config", "--set", "/log/file/rotation_size=0"], capture_output=True, text=True
    )
    assert result.returncode != 0 and "/log/file/rotation_size" in result.stderr, result

    config["instruments"].pop()  # BTC still has a feed but no instrument definition.
    config_file.write_text(json.dumps(config))
    result = subprocess.run([*command, "--check-config"], capture_output=True, text=True)
    assert result.returncode != 0 and btc in result.stderr, result


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        check_replay(sys.argv[1], Path(folder))
