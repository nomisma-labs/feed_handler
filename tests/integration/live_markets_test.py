# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Run Coinbase, Crypto.com and HTX profiles together against local TLS WebSockets."""

import gzip
import json
import signal
import sys
import tempfile
from contextlib import ExitStack
from pathlib import Path

from live_feeder_test import (accept_subscription, normalize_output, read_exact, read_text, send, start_feeder,
                              tls_context)
from okx_feed_replay_test import utc_timestamp


def send_htx(peer, message):
    send(peer, gzip.compress(json.dumps(message).encode()))


def check_subscription(exchange, symbols, request, peer):
    if exchange == "coinbase_spot":
        assert request["type"] == "subscribe" and sorted(request["product_ids"]) == symbols, request
        assert sorted(request["channels"]) == ["heartbeat", "level2_batch", "matches", "ticker"], request
        send(peer, {"type": "subscriptions", "channels": request["channels"]})
    elif exchange == "coinbase_perp":
        assert request["jsonrpc"] == "2.0" and request["method"] == "public/subscribe" and request["id"] == 1
        topics = request["params"]["channels"]
        assert sorted(topics) == sorted(f"{channel}.{symbol}.100ms" for symbol in symbols
                                        for channel in ("book", "ticker", "trades")), request
        send(peer, {"jsonrpc": "2.0", "id": 1, "result": topics[::-1]})
    elif exchange.startswith("crypto_com_"):
        assert request["method"] == "subscribe" and request["nonce"] > 0 and request["id"] == 1, request
        params = request["params"]
        assert sorted(params["channels"]) == sorted(
            topic for name in symbols for topic in (f"book.{name}.50", f"ticker.{name}", f"trade.{name}")), request
        assert params["book_subscription_type"] == "SNAPSHOT_AND_UPDATE" and params["book_update_frequency"] == 10
    else:
        assert exchange in ("htx_spot", "htx_perp")
        topics = [f"market.{name}.{channel}" for name in symbols for channel in ("bbo", "trade.detail", "depth.step0")]
        requests = [request] + [json.loads(read_text(peer)) for _ in topics[1:]]
        assert sorted(row["sub"] for row in requests) == sorted(topics), requests
        assert len({row["id"] for row in requests}) == len(topics)
        for row in requests:
            send_htx(peer, {"status": "ok", "subbed": row["sub"], "id": row["id"]})


def send_crypto_com_book(peer, symbol):
    topic = f"book.{symbol}.50"
    send(peer, {"id": 1, "method": "subscribe", "code": 0, "channel": topic})
    snapshot = {"t": 123, "u": 41, "bids": [["99", "2", "1"]], "asks": [["101", "3", "1"]]}
    delta = {"t": 124, "pu": 41, "u": 47, "update": {"bids": [["100", "5", "1"]], "asks": []}}
    for channel, row in (("book", snapshot), ("book.update", delta)):
        result = {"instrument_name": symbol, "subscription": topic, "channel": channel, "depth": 50, "data": [row]}
        send(peer, json.dumps({"id": -1, "method": "subscribe", "code": 0, "result": result}, separators=(",", ":")))


def send_ticker(exchange, peer, symbol, bid):
    ask = bid + 1
    if exchange == "coinbase_spot":
        message = {"type": "ticker", "time": "2026-12-10T05:53:39.739609Z",
                   "best_bid": str(bid), "best_bid_size": "2", "best_ask": str(ask), "best_ask_size": "3"}
        if symbol is not None:
            message["product_id"] = symbol
        send(peer, message)
    elif exchange == "coinbase_perp":
        data = {"timestamp": 123, "instrument_name": symbol, "best_bid_price": bid, "best_bid_amount": 2,
                "best_ask_price": ask, "best_ask_amount": 3}
        send(peer, {"jsonrpc": "2.0", "method": "subscription",
                    "params": {"channel": f"ticker.{symbol}.100ms", "data": data}})
    elif exchange.startswith("crypto_com_"):
        # An initial subscribe reply carries market data in the same frame.
        result = {"channel": "ticker", "data": [{"b": str(bid), "bs": "2", "k": str(ask), "ks": "3", "t": 123}]}
        if symbol is not None:
            result["instrument_name"] = symbol
        send(peer, json.dumps({"id": 1, "method": "subscribe", "code": 0, "result": result}, separators=(",", ":")))
    else:
        tick = ({"bid": bid, "bidSize": 2, "ask": ask, "askSize": 3, "quoteTime": 123}
                if exchange == "htx_spot" else {"bid": [bid, 2], "ask": [ask, 3], "ts": 123})
        send_htx(peer, {"ch": f"market.{symbol}.bbo", "tick": tick})


def check_heartbeat(exchange, peer):
    # The reply confirms that the peer has consumed the preceding data frames before shutdown.
    if exchange.startswith("crypto_com_"):
        send(peer, {"method": "public/heartbeat", "id": 1796882422340, "code": 0})
        assert json.loads(read_text(peer)) == {"method": "public/respond-heartbeat", "id": 1796882422340}
    elif exchange.startswith("htx_"):
        send_htx(peer, {"ping": 1796882422340})
        assert json.loads(read_text(peer)) == {"pong": 1796882422340}
    else:
        peer.sendall(b"\x89\x00")
        assert read_exact(peer, 6)[:2] == b"\x8a\x80"  # Empty, masked WebSocket pong.


def check_profiles(feeder, root, tls, config, *, symbol_count):
    expected = []
    with ExitStack() as stack:
        client, listener = start_feeder(stack, feeder, root, config)
        exchanges = set(config["feed_handler"])
        assert len(exchanges) == 6
        while exchanges:
            exchange, request, peer = accept_subscription(stack, listener, tls)
            exchanges.remove(exchange)
            symbols = sorted(item["symbol"].split(".", 1)[1] for item in config["instruments"]
                             if item["symbol"].startswith(exchange + "."))
            assert len(symbols) == symbol_count, symbols
            check_subscription(exchange, symbols, request, peer)
            if exchange == "coinbase_spot":
                # Snapshots can omit the exchange timestamp.
                send(peer, {"type": "snapshot", "product_id": symbols[0], "bids": [["99", "2"]], "asks": [["100", "3"]]})
            elif exchange.startswith("crypto_com_"):
                send_crypto_com_book(peer, symbols[0])
            # Coinbase spot and Crypto.com carry the symbol separately from the channel.
            separate_symbol = exchange == "coinbase_spot" or exchange.startswith("crypto_com_")
            for symbol in symbols:
                bid = 100 + len(expected)
                send_ticker(exchange, peer, None if separate_symbol and symbol_count == 1 else symbol, bid)
                expected.append(f"{utc_timestamp(0)} {exchange}.{symbol} ticker 0 bid={bid}:2 ask={bid + 1}:3")
            if symbol_count > 1:
                send_ticker(exchange, peer, "UNSUBSCRIBED", 1)
                if separate_symbol:
                    send_ticker(exchange, peer, None, 2)
            check_heartbeat(exchange, peer)
        client.send_signal(signal.SIGINT)
        output, _ = client.communicate(timeout=4)
        assert client.returncode == 0, output
        assert any(" coinbase_spot." in line and " finish_ob_update " in line for line in output.splitlines()), output
        for exchange in ("crypto_com_spot", "crypto_com_perp"):
            spreads = [float(line.split("spread:")[1]) for line in output.splitlines()
                       if f" {exchange}." in line and " finish_ob_update " in line]
            assert spreads == [2, 1], output
        received = [line for line in normalize_output(output).splitlines() if " ticker " in line]
        assert sorted(received) == sorted(expected), output


def check_rejection(feeder, root, tls, config, exchange, error):
    case = {**config, "feed_handler": {exchange: config["feed_handler"][exchange]}}
    if exchange == "crypto_com_perp":
        case["feed_handler"][exchange] = {"channels": ["unsupported"]}
    with ExitStack() as stack:
        client, listener = start_feeder(stack, feeder, root, case)
        market, request, peer = accept_subscription(stack, listener, tls)
        assert market == exchange
        if exchange == "crypto_com_perp":
            # A subscription without depth must omit the book options.
            assert set(request["params"]) == {"channels"}, request
        reply = send_htx if exchange.startswith("htx_") else send
        reply(peer, error)
        output, _ = client.communicate(timeout=4)
        assert client.returncode == 1 and "rejected" in output, output


if __name__ == "__main__":
    feeder, openssl, generated = sys.argv[1:]
    config = {"instruments": [], "feed_handler": {}}
    for profile in ("coinbase", "crypto_com", "htx"):
        source = json.loads((Path(generated) / profile / "live_feeder.json").read_text())
        config["instruments"].extend(source["instruments"])
        config["feed_handler"].update(source["feed_handler"])
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        tls = tls_context(root, openssl)
        check_profiles(feeder, root, tls, config, symbol_count=2)
        single = [next(item for item in config["instruments"] if item["symbol"].startswith(exchange + "."))
                  for exchange in config["feed_handler"]]
        check_profiles(feeder, root, tls, {**config, "instruments": single}, symbol_count=1)
        check_rejection(feeder, root, tls, config, "coinbase_spot", {"type": "error", "message": "rejected"})
        check_rejection(feeder, root, tls, config, "coinbase_perp", {"id": 1, "error": {"message": "rejected"}})
        check_rejection(feeder, root, tls, config, "crypto_com_perp",
                        {"id": 1, "method": "subscribe", "code": 400, "message": "rejected"})
        check_rejection(feeder, root, tls, config, "htx_spot", {"status": "error", "err-msg": "rejected"})
