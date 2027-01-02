# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

import json
import subprocess
import sys
import tempfile
from pathlib import Path

from deribit_feed_replay_test import book, subscription
from okx_feed_replay_test import expected_book, expected_finish, utc_timestamp


# Encode the same spot and perpetual events in each exchange's wire format.
def coinbase():
    spot, perp = "BTC-USD", "BTC_USDC-PERPETUAL"

    def message(kind, **fields):
        if kind != "snapshot":
            fields.setdefault("time", "1970-01-01T00:00:00.010001Z")
        return json.dumps({"type": kind, "product_id": spot, **fields})

    return {
        f"coinbase_spot.{spot}": [
            (10000, message("heartbeat")),
            (11000, message("snapshot", bids=[["100.5", "2"], ["99", "1"]], asks=[["101.5", "3"]])),
            (13000, message("ticker", best_bid="100.5", best_bid_size="2", best_ask="101.5", best_ask_size="3")),
            # Coinbase reports the maker, so these must produce a buy followed by a sell.
            (15000, message("last_match", time="1970-01-01T00:00:00Z",
                            trade_id=41, side="sell", price="101.5", size="0.125")),
            (15000, message("match", time="1970-01-01T00:00:00.01Z",
                            trade_id=42, side="buy", price="100.5", size="0.25")),
            (17000, message("l2update", changes=[["sell", "101.5", "0"], ["buy", "100.5", "0"],
                                                 ["sell", "102", "9"]])),
        ],
        f"coinbase_perp.{perp}": [
            (12000, book(perp, 11, 101, [["new", 200, 11]], [["new", 201, 12]])),
            (14000, subscription(f"ticker.{perp}", {
                "timestamp": 13, "best_bid_price": 200, "best_bid_amount": 11,
                "best_ask_price": 201, "best_ask_amount": 12,
            })),
            (16000, subscription(f"trades.{perp}", [
                {"timestamp": 15, "trade_id": "1001373457812970001", "direction": "sell", "price": 200, "amount": 7},
            ])),
            (18000, book(perp, 17, 102, [["delete", 200, 0], ["new", 199, 5]], [], previous=101)),
        ],
    }


def crypto_com():
    spot, perp = "BTC_USDT", "BTCUSD-PERP"

    def result(name, channel, *rows):
        # Initial ticker and trade replies carry data, whereas the book acknowledgment does not.
        payload = {"instrument_name": name, "channel": channel, "data": rows}
        is_book = channel in ("book", "book.update")
        if is_book:
            depth = 50 if name == spot else 10
            payload.update(depth=depth, subscription=f"book.{name}.{depth}")
        return json.dumps({"id": -1 if is_book else 1, "method": "subscribe", "code": 0, "result": payload})

    return {
        f"crypto_com_spot.{spot}": [
            (10000, json.dumps({"id": 1, "method": "subscribe", "code": 0, "channel": f"book.{spot}.50"})),
            # Exercise insertions before the last level and replacement of a repeated price.
            (11000, result(spot, "book", {
                "t": 10, "u": 41, "bids": [["99", "1", "1"], ["100.5", "4", "1"], ["100.5", "2", "1"]],
                "asks": [["101.5", "3", "1"]],
            })),
            (13000, result(spot, "ticker", {"t": 12, "b": "100.5", "bs": "2", "k": "101.5", "ks": "3"})),
            (15000, result(spot, "trade", {"t": 13, "d": "41", "s": "BUY", "p": "101.5", "q": "0.125"},
                           {"t": 14, "d": "42", "s": "SELL", "p": "100.5", "q": "0.25"})),
            (17000, result(spot, "book.update", {"t": 16, "pu": 41, "u": 47, "update": {
                "bids": [["100.5", "0", "0"]], "asks": [["101.5", "0", "0"], ["102", "9", "2"]],
            }})),
        ],
        f"crypto_com_perp.{perp}": [
            (10500, json.dumps({"id": 1, "method": "subscribe", "code": 0, "result": None})),
            # Snapshot-only ten-level captures must still replace the whole book on every row.
            (12000, result(perp, "book", {"t": 11, "u": 51, "bids": [["200", "11", "2"]], "asks": [["201", "12", "1"]]})),
            (14000, result(perp, "ticker", {"t": 13, "b": "200", "bs": "11", "k": "201", "ks": "12"})),
            (16000, result(perp, "trade", {"t": 15, "d": "1001373457812970001", "s": "SELL", "p": "200", "q": "7"})),
            (18000, result(perp, "book", {"t": 17, "u": 59, "bids": [["199", "5", "1"]], "asks": [["201", "12", "1"]]})),
        ],
    }


def htx():
    spot, perp = "btcusdt", "BTC-USDT"

    def message(name, channel, **tick):
        return json.dumps({"ch": f"market.{name}.{channel}", "tick": tick})

    return {
        f"htx_spot.{spot}": [
            (10000, json.dumps({"ping": 9})),
            (11000, message(spot, "depth.step0", ts=10, bids=[[99, 1], [100.5, 4], [100.5, 2]],
                            asks=[[102, 1], [101.5, 3], [102, 0]])),
            (13000, message(spot, "bbo", quoteTime=12, bid=100.5, bidSize=2, ask=101.5, askSize=3)),
            (15000, message(spot, "trade.detail", data=[
                {"id": 1964210697411742140263007387, "tradeId": 41, "ts": 13,
                 "price": 101.5, "amount": 0.125, "direction": "buy"},
                {"id": 1964210697411742140263007388, "tradeId": 42, "ts": 14,
                 "price": 100.5, "amount": 0.25, "direction": "sell"},
            ])),
            (17000, message(spot, "depth.step0", ts=16, bids=[[99, 1]], asks=[[102, 9]])),
        ],
        f"htx_perp.{perp}": [
            (12000, message(perp, "depth.step0", ts=11, bids=[[200, 11]], asks=[[201, 12]])),
            (14000, message(perp, "bbo", ts=13, bid=[200, 11], ask=[201, 12])),
            (16000, message(perp, "trade.detail", data=[
                {"id": 1001373457812970001, "ts": 15, "price": 200,
                 "amount": 7, "quantity": 0.007, "direction": "sell"},
            ])),
            (18000, message(perp, "depth.step0", ts=17, bids=[[199, 5]], asks=[[201, 12]])),
        ],
    }


def check_replay(binary, session):
    exchange = binary.stem.removesuffix("_feed_replay")
    records = {"coinbase": coinbase, "crypto_com": crypto_com, "htx": htx}[exchange]()
    spot, perp = records
    config = {
        "instruments": [
            {"symbol": symbol, "tick_size": 0.1, "lot_size": 1e-8, "min_ord_size": 1e-5} for symbol in records
        ],
        "file_feeder": {symbol: str(session) for symbol in records},
    }
    config_file = session / f"{binary.stem}.json"
    config_file.write_text(json.dumps(config))
    files = []
    for symbol, rows in records.items():
        path = f"{symbol}.dat"
        files.append({"symbol": symbol.split(".", 1)[1], "path": path})
        (session / path).write_text("".join(f"{ts} {payload}\n" for ts, payload in rows))
    (session / "meta").mkdir()
    (session / "meta/index.json").write_text(json.dumps({"files": files}))

    result = subprocess.run([binary, "--config", config_file], capture_output=True, text=True)
    assert result.returncode == 0, (result.stdout, result.stderr)
    lines = result.stdout.splitlines()
    ordered = sorted(((ts, symbol, payload) for symbol, rows in records.items() for ts, payload in rows),
                     key=lambda entry: entry[0])
    raw = [f"{ts} {symbol} {payload}" for ts, symbol, payload in ordered]
    assert [line for line in lines if line in raw] == raw, result.stdout
    assert [line for line in lines if line not in raw] == [
        "-3600000000 sim::started 1969-12-31 23:00:00.000000Z",
        *expected_book(11000, spot, 1, asks=[(101.5, 3)], bids=[(100.5, 2), (99, 1)]),
        *expected_book(12000, perp, 1, asks=[(201, 12)], bids=[(200, 11)]),
        f"{utc_timestamp(13000)} {spot} ticker 13000 bid=100.5:2 ask=101.5:3",
        f"{utc_timestamp(14000)} {perp} ticker 14000 bid=200:11 ask=201:12",
        f"{utc_timestamp(15000)} {spot} trade 15000 id=41 side=buy level=101.5:0.125",
        f"{utc_timestamp(15000)} {spot} trade 15000 id=42 side=sell level=100.5:0.25",
        f"{utc_timestamp(16000)} {perp} trade 16000 id=1001373457812970001 side=sell level=200:7",
        # Incremental changes preserve untouched levels. Replacement snapshots discard stale levels.
        *expected_book(17000, spot, 3, asks=[(102, 9)], bids=[(99, 1)]),
        *expected_book(18000, perp, 2, asks=[(201, 12)], bids=[(199, 5)]),
        expected_finish(18000),
    ], result.stdout

    if exchange == "coinbase":
        spot_file = session / f"{spot}.dat"
        original = spot_file.read_text()
        for invalid in ("1970-01-01 00:00:00Z", "1970-01-01T00:00:00.Z",
                        "1970-01-01T00:00:00.1234567Z", "1970-02-29T00:00:00Z"):
            spot_file.write_text(original.replace("1970-01-01T00:00:00.010001Z", invalid))
            result = subprocess.run([binary, "--config", config_file], capture_output=True, text=True)
            assert result.returncode != 0 and "Invalid Coinbase timestamp" in result.stderr, result.stderr
        spot_file.write_text(original)

        gap = book(perp.split(".", 1)[1], 18, 104, [], [], previous=103)
        with (session / f"{perp}.dat").open("a") as file:
            file.write(f"19000 {gap}\n")
        result = subprocess.run([binary, "--config", config_file], capture_output=True, text=True)
        assert result.returncode != 0 and "book gap before change 104" in result.stderr, result.stderr
        assert "finish_ob_update 19000" not in result.stdout


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        check_replay(Path(sys.argv[1]), Path(folder))
