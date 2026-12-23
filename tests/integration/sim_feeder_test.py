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
        "sim_feeder": {btc: str(okx), eth: str(okx), perp: str(deribit)},
        "feed_handler": {"okx_spot": {}, "deribit_perp": {}},
    }
    config_file = root / "sim_feeder.json"
    command = [binary, "--config", config_file]
    config_file.write_text(json.dumps(config))
    checked = subprocess.run([*command, "--check-config"], capture_output=True, text=True, check=True)
    assert '"file_feeder"' not in checked.stdout, checked.stdout

    btc_snapshot = okx_message("books", [{"ts": "8", "bids": [["100", "2"]], "asks": [["101", "1"]]}],
                               action="snapshot")
    eth_snapshot = okx_message("books", [{"ts": "9", "bids": [["10", "3"]], "asks": [["12", "4"]]}],
                               inst_id="ETH-USDT", action="snapshot")
    btc_change = okx_message("books", [{"ts": "11", "bids": [["100", "6"]], "asks": []}], action="update")
    eth_change = okx_message("books", [{"ts": "12", "bids": [], "asks": [["12", "7"]]}],
                             inst_id="ETH-USDT", action="update")
    ticker = okx_message("tickers", [{"ts": "13", "bidPx": "100", "bidSz": "6", "askPx": "101", "askSz": "1"}])
    first = 10000
    minute = first + 60_000_000
    hour = first + 3_600_000_000
    write_capture(okx, {
        btc: [(first, btc_snapshot), (minute, btc_change), (hour + 1, ticker)],
        eth: [(first, eth_snapshot), (hour, eth_change)],
    })
    snapshot = book("BTC-PERPETUAL", 9, 201, [["new", 200, 10]], [["new", 201, 20]])
    change = book("BTC-PERPETUAL", 11, 203, [["delete", 200, 0], ["new", 199, 5]], [], previous=201)
    trade = subscription("trades.BTC-PERPETUAL", [
        {"timestamp": 14, "trade_id": "43", "direction": "sell", "price": 199, "amount": 5},
    ])
    write_capture(deribit, {perp: [(first, snapshot), (minute, change), (hour + 2, trade)]})

    # Ties follow instrument IDs across exchanges. Each change keeps its own untouched side.
    result = subprocess.run(command, capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
    lines = result.stdout.splitlines()
    assert lines == [
        "-3600000000 feed_started 1969-12-31 23:00:00.000000Z",
        *expected_book(first, eth, 2, asks=[(12, 4)], bids=[(10, 3)]),
        *expected_book(first, perp, 1, asks=[(201, 20)], bids=[(200, 10)]),
        *expected_book(first, btc, 1, asks=[(101, 1)], bids=[(100, 2)]),
        *expected_book(minute, perp, 2, asks=[(201, 20)], bids=[(199, 5)]),
        *expected_book(minute, btc, 1, asks=[(101, 1)], bids=[(100, 6)]),
        *expected_book(hour, eth, 2, asks=[(12, 7)], bids=[(10, 3)]),
        f"{utc_timestamp(hour + 1)} {btc} ticker {hour + 1} bid=100:6 ask=101:1",
        f"{utc_timestamp(hour + 2)} {perp} trade {hour + 2} id=43 side=sell level=199:5",
        expected_finish(hour + 2),
    ], result.stdout

    # Both exchanges have an update exactly one minute after the first record.
    config["sim_feeder"]["stop_after"] = "1m"
    config_file.write_text(json.dumps(config))
    limited = subprocess.run(command, capture_output=True, text=True, check=True)
    end = next(i for i, line in enumerate(lines) if f"{eth} finish_ob_update {hour}" in line)
    assert limited.stdout.splitlines() == [*lines[:end], expected_finish(minute)], limited.stdout

    # The record one microsecond past the hour is excluded.
    through_hour = [*command, "--set", "/sim_feeder/stop_after=1h"]
    result = subprocess.run(through_hour, capture_output=True, text=True, check=True)
    assert result.stdout.splitlines() == [*lines[:-3], expected_finish(hour)], result.stdout

    cleared = subprocess.run([*command, "--set", "/sim_feeder/stop_after=null"],
                             capture_output=True, text=True, check=True)
    assert cleared.stdout.splitlines() == lines, cleared.stdout

    # Durations beyond the clock range allow the complete capture to replay.
    for duration in ("999999999999h", "18446744073709551616m", None):
        config["sim_feeder"]["stop_after"] = duration
        config_file.write_text(json.dumps(config))
        unlimited = subprocess.run(command, capture_output=True, text=True, check=True)
        assert unlimited.stdout.splitlines() == lines, unlimited.stdout

    # A gap in one child interrupts the whole replay before any later records.
    gap = book("BTC-PERPETUAL", 12, 206, [], [], previous=205)
    with (deribit / "BTC-PERPETUAL.dat").open("a") as stream:
        stream.write(f"{hour + 3} {gap}\n")
    with (okx / "BTC-USDT.dat").open("a") as stream:
        stream.write(f"{hour + 4} {ticker}\n")
    failed = subprocess.run(command, capture_output=True, text=True)
    assert failed.returncode != 0 and "book gap before change 206" in failed.stderr, failed
    assert failed.stdout.splitlines() == lines[:-1], failed.stdout

    for duration in ("", "0m", "-1h", "1.5h", "30s", "1h30m", "10", 1):
        config["sim_feeder"]["stop_after"] = duration
        config_file.write_text(json.dumps(config))
        result = subprocess.run([*command, "--check-config"], capture_output=True, text=True)
        assert result.returncode != 0 and "stop_after" in result.stderr, result
    del config["sim_feeder"]["stop_after"]

    for invalid, diagnostic in (
        ({"sim_feeder": {"stop_after": "2m"}}, "/sim_feeder"),
        ({"sim_feeder": {**config["sim_feeder"], btc: ""}}, f"/sim_feeder/{btc}"),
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
