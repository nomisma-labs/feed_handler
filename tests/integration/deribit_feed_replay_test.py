# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

import json
import subprocess
import sys
import tempfile
from pathlib import Path


def subscription(channel, data):
    params = {"channel": f"{channel}.100ms", "data": data}
    return json.dumps({"jsonrpc": "2.0", "method": "subscription", "params": params})


def book(name, timestamp, change_id, bids, asks, previous=None):
    data = {"instrument_name": name, "timestamp": timestamp, "change_id": change_id,
            "type": "snapshot" if previous is None else "change", "bids": bids, "asks": asks}
    if previous is not None:
        data["prev_change_id"] = previous
    return subscription(f"book.{name}", data)


def expected_book(received_at, symbol, spread, *, asks, bids):
    rows = [("Ask price", "Size"), *(asks or [("-", "-")]), ("Bid price", "Size"), *(bids or [("-", "-")])]
    return [
        f"1970-01-01 00:00:00.{received_at:06d}Z {symbol} finish_ob_update {received_at} spread:{spread}",
        *(f"{price:>24} | {size:>24}" for price, size in rows),
    ]


def check_replay(binary, session):
    spot = "deribit_spot.BTC_USDT"
    perp = "deribit_perp.BTC-PERPETUAL"
    config = {
        "instruments": [
            {"symbol": spot, "tick_size": 0.1, "lot_size": 1e-8, "min_ord_size": 1e-5},
            {"symbol": perp, "tick_size": 0.5, "lot_size": 10, "min_ord_size": 10},
        ],
        "file_feeder": {spot: str(session), perp: str(session)},
    }
    config_file = session / "deribit_feed_replay.json"
    config_file.write_text(json.dumps(config))
    files = [{"symbol": "BTC_USDT", "path": "spot.dat"}, {"symbol": "BTC-PERPETUAL", "path": "perp.dat"}]
    (session / "meta").mkdir()
    (session / "meta/index.json").write_text(json.dumps({"files": files}))

    ack = json.dumps({"jsonrpc": "2.0", "id": 1,
                      "result": ["book.BTC_USDT.100ms", "ticker.BTC_USDT.100ms", "trades.BTC_USDT.100ms"]})
    snapshot = book("BTC_USDT", 10, 101, [["new", 100, 1], ["new", 99, 2]], [["new", 101, 2.153e-5]])
    ticker = subscription("ticker.BTC_USDT", {
        "instrument_name": "BTC_USDT", "timestamp": 12, "best_bid_price": 100, "best_bid_amount": 1,
        "best_ask_price": 101, "best_ask_amount": 2.153e-5,
    })
    trades = subscription("trades.BTC_USDT", [
        {"instrument_name": "BTC_USDT", "timestamp": 13, "trade_id": "USDT-41",
         "direction": "buy", "price": 101, "amount": 0.125},
        {"instrument_name": "BTC_USDT", "timestamp": 14, "trade_id": "USDT-42",
         "direction": "sell", "price": 100, "amount": 0.25},
    ])
    # Revisit the best bid after a worse price, then replace the same price again.
    change = book("BTC_USDT", 15, 108, [["change", 99, 3], ["change", 100, 4], ["change", 100, 5]],
                  [["delete", 101, 0], ["new", 101.5, 0.75]], previous=101)
    empty = book("BTC_USDT", 17, 109, [], [], previous=108)
    reset = book("BTC_USDT", 18, 120, [["new", 98, 1]], [])
    (session / "spot.dat").write_text(
        f"10000 {ack}\n11000 {snapshot}\n13000 {ticker}\n15000 {trades}\n16000 {change}\n18000 {empty}\n19000 {reset}\n"
    )

    perp_snapshot = book("BTC-PERPETUAL", 11, 201, [["new", 150, 10]], [["new", 150.5, 50]])
    perp_trade = subscription("trades.BTC-PERPETUAL", [
        {"instrument_name": "BTC-PERPETUAL", "timestamp": 13, "trade_id": "43",
         "direction": "sell", "price": 150, "amount": 20, "contracts": 2},
    ])
    perp_change = book("BTC-PERPETUAL", 16, 202, [["change", 150, 30]], [], previous=201)
    (session / "perp.dat").write_text(f"12000 {perp_snapshot}\n14000 {perp_trade}\n17000 {perp_change}\n")

    result = subprocess.run([binary, "--config", config_file], capture_output=True, text=True)
    assert result.returncode == 0, (result.stdout, result.stderr)
    updated = {"asks": [("101.5", "0.75000000")], "bids": [("100.0", "5.00000000"), ("99.0", "3.00000000")]}
    assert result.stdout.splitlines() == [
        "-3600000000 feed_started 1969-12-31 23:00:00.000000Z",
        f"10000 {spot} {ack}",
        f"11000 {spot} {snapshot}",
        *expected_book(11000, spot, "1.0", asks=[("101.0", "0.00002153")],
                       bids=[("100.0", "1.00000000"), ("99.0", "2.00000000")]),
        f"12000 {perp} {perp_snapshot}",
        *expected_book(12000, perp, "0.5", asks=[("150.5", "50")], bids=[("150.0", "10")]),
        f"13000 {spot} {ticker}",
        f"1970-01-01 00:00:00.013000Z {spot} ticker 13000 bid=100:1 ask=101:0.00002153",
        f"14000 {perp} {perp_trade}",
        f"1970-01-01 00:00:00.014000Z {perp} trade 14000 id=43 side=sell level=150:20",
        f"15000 {spot} {trades}",
        f"1970-01-01 00:00:00.015000Z {spot} trade 15000 id=USDT-41 side=buy level=101:0.125",
        f"1970-01-01 00:00:00.015000Z {spot} trade 15000 id=USDT-42 side=sell level=100:0.25",
        f"16000 {spot} {change}",
        *expected_book(16000, spot, "1.5", **updated),
        f"17000 {perp} {perp_change}",
        *expected_book(17000, perp, "0.5", asks=[("150.5", "50")], bids=[("150.0", "30")]),
        f"18000 {spot} {empty}",
        *expected_book(18000, spot, "1.5", **updated),
        f"19000 {spot} {reset}",
        *expected_book(19000, spot, "none", asks=[], bids=[("98.0", "1.00000000")]),
        "19000 feed_finished 1970-01-01 00:00:00.019000Z",
    ], result.stdout


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        check_replay(sys.argv[1], Path(folder))
