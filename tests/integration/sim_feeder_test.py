# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

import json
import subprocess
import sys
import tempfile
from pathlib import Path

from deribit_feed_replay_test import book, subscription
from okx_feed_replay_test import expected_book, expected_finish, okx_message, utc_timestamp


def write_capture(folder, streams):
    (folder / "meta").mkdir(parents=True)
    files = []
    for symbol, rows in streams.items():
        name = symbol.split(".", 1)[1]
        files.append({"symbol": name, "path": f"{name}.dat"})
        (folder / f"{name}.dat").write_text("".join(f"{ts} {payload}\n" for ts, payload in rows))
    (folder / "meta/index.json").write_text(json.dumps({"files": files}))


def check_replay(binary, root):
    btc, eth = "okx_spot.BTC-USDT", "okx_spot.ETH-USDT"
    perp = "deribit_perp.BTC-PERPETUAL"
    unused = "okx_perp.BTC-USDT-SWAP"
    okx, deribit = root / "okx", root / "deribit"
    config = {
        "log": {"level": "error"},
        # An unused instrument leaves a gap in the IDs of the three active streams.
        "instruments": [
            {"symbol": symbol, "tick_size": 0.1, "lot_size": 1e-8, "min_ord_size": 1e-5}
            for symbol in (eth, unused, perp, btc)
        ],
        "file_feeder": {btc: str(okx), eth: str(okx), perp: str(deribit), "max_events": None},
        "feed_handler": {"okx_spot": {}, "deribit_perp": {}},
    }
    config_file = root / "sim_feeder.json"
    command = [binary, "--config", config_file]
    config_file.write_text(json.dumps(config))
    subprocess.run([*command, "--check-config"], capture_output=True, text=True, check=True)

    btc_snapshot = okx_message("books", [{"ts": "8", "bids": [["100", "2"]], "asks": [["101", "1"]]}],
                               action="snapshot")
    eth_snapshot = okx_message("books", [{"ts": "9", "bids": [["10", "3"]], "asks": [["12", "4"]]}],
                               inst_id="ETH-USDT", action="snapshot")
    btc_change = okx_message("books", [{"ts": "11", "bids": [["100", "6"]], "asks": []}], action="update")
    eth_change = okx_message("books", [{"ts": "12", "bids": [], "asks": [["12", "7"]]}],
                             inst_id="ETH-USDT", action="update")
    ticker = okx_message("tickers", [{"ts": "13", "bidPx": "100", "bidSz": "6", "askPx": "101", "askSz": "1"}])
    write_capture(okx, {
        btc: [(10000, btc_snapshot), (11000, btc_change), (14000, ticker)],
        eth: [(10000, eth_snapshot), (13000, eth_change)],
    })
    snapshot = book("BTC-PERPETUAL", 9, 201, [["new", 200, 10]], [["new", 201, 20]])
    change = book("BTC-PERPETUAL", 11, 203, [["delete", 200, 0], ["new", 199, 5]], [], previous=201)
    trade = subscription("trades.BTC-PERPETUAL", [
        {"timestamp": 14, "trade_id": "43", "direction": "sell", "price": 199, "amount": 5},
    ])
    write_capture(deribit, {perp: [(10000, snapshot), (12000, change), (15000, trade)]})

    # Ties follow instrument IDs across exchanges. Each change keeps its own untouched side.
    result = subprocess.run(command, capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
    lines = result.stdout.splitlines()
    assert lines == [
        "-3600000000 feed_started 1969-12-31 23:00:00.000000Z",
        *expected_book(10000, eth, 2, asks=[(12, 4)], bids=[(10, 3)]),
        *expected_book(10000, perp, 1, asks=[(201, 20)], bids=[(200, 10)]),
        *expected_book(10000, btc, 1, asks=[(101, 1)], bids=[(100, 2)]),
        *expected_book(11000, btc, 1, asks=[(101, 1)], bids=[(100, 6)]),
        *expected_book(12000, perp, 2, asks=[(201, 20)], bids=[(199, 5)]),
        *expected_book(13000, eth, 2, asks=[(12, 7)], bids=[(10, 3)]),
        f"{utc_timestamp(14000)} {btc} ticker 14000 bid=100:6 ask=101:1",
        f"{utc_timestamp(15000)} {perp} trade 15000 id=43 side=sell level=199:5",
        expected_finish(15000),
    ], result.stdout

    # One global limit, even if it ends replay in the middle of a timestamp tie.
    limited = [*command, "--set", "/file_feeder/max_events=2"]
    result = subprocess.run(limited, capture_output=True, text=True, check=True)
    end = next(i for i, line in enumerate(lines) if f"{btc} finish_ob_update" in line)
    assert result.stdout.splitlines() == [*lines[:end], expected_finish(10000)], result.stdout

    empty = subprocess.run([*command, "--set", "/file_feeder/max_events=0"], capture_output=True, text=True, check=True)
    assert not empty.stdout, empty.stdout

    # A gap in one child interrupts the whole replay before any later records.
    gap = book("BTC-PERPETUAL", 12, 206, [], [], previous=205)
    with (deribit / "BTC-PERPETUAL.dat").open("a") as stream:
        stream.write(f"16000 {gap}\n")
    with (okx / "BTC-USDT.dat").open("a") as stream:
        stream.write(f"17000 {ticker}\n")
    failed = subprocess.run(command, capture_output=True, text=True)
    assert failed.returncode != 0 and "book gap before change 206" in failed.stderr, failed
    assert failed.stdout.splitlines() == lines[:-1], failed.stdout

    for invalid, diagnostic in (
        ({"instruments": config["instruments"][:-1]}, btc),
        ({"feed_handler": {**config["feed_handler"], "deribit_perp": []}}, "deribit_perp"),
        ({"feed_handler": {**config["feed_handler"], "binance_spot": {}}}, "binance_spot"),
        ({"feed_handler": {"okx_spot": {}}}, "deribit_perp"),
        ({"feed_handler": {**config["feed_handler"], "okx_perp": {}}}, "okx_perp"),
    ):
        config_file.write_text(json.dumps({**config, **invalid}))
        result = subprocess.run([*command, "--check-config"], capture_output=True, text=True)
        assert result.returncode != 0 and diagnostic in result.stderr, result


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        check_replay(sys.argv[1], Path(folder))
