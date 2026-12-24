# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Exercise OKX and Deribit together using local TLS WebSockets."""

import base64
import hashlib
import json
import os
import re
import select
import signal
import socket
import ssl
import struct
import subprocess
import sys
import tempfile
from contextlib import ExitStack
from pathlib import Path

from okx_feed_replay_test import expected_book, utc_timestamp


def read_exact(peer, count):
    data = bytearray()
    while len(data) < count:
        chunk = peer.recv(count - len(data))
        if not chunk:
            raise EOFError("live feeder closed the connection")
        data.extend(chunk)
    return bytes(data)


def read_text(peer):
    opcode, length = read_exact(peer, 2)
    assert opcode == 0x81 and length & 128
    length &= 127
    if length == 126:
        length, = struct.unpack("!H", read_exact(peer, 2))
    mask = read_exact(peer, 4)
    return bytes(byte ^ mask[i % 4] for i, byte in enumerate(read_exact(peer, length)))


def send(peer, message):
    if isinstance(message, bytes):
        opcode, payload = b"\x82", message
    else:
        opcode, payload = b"\x81", (message if isinstance(message, str) else json.dumps(message)).encode()
    length = bytes([len(payload)]) if len(payload) < 126 else b"\x7e" + struct.pack("!H", len(payload))
    peer.sendall(opcode + length + payload)


def accept_subscription(stack, listener, tls):
    raw, _ = listener.accept()
    raw.settimeout(6)
    peer = stack.enter_context(tls.wrap_socket(raw, server_side=True))
    request = bytearray()
    while not request.endswith(b"\r\n\r\n"):
        request.extend(read_exact(peer, 1))
    lines = request.decode().splitlines()
    path = lines[0].split()[1]
    assert lines[0] == f"GET {path} HTTP/1.1" and path.startswith("/public/")
    key = next(line.split(": ")[1] for line in lines if line.lower().startswith("sec-websocket-key:"))
    accept = base64.b64encode(hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest())
    peer.sendall(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                 b"Sec-WebSocket-Accept: " + accept + b"\r\n\r\n")
    return path.removeprefix("/public/"), json.loads(read_text(peer)), peer


def subscribe_okx(peer, request, reject):
    assert request["op"] == "subscribe"
    args = request["args"]
    for arg in args:
        send(peer, {"event": "subscribe", "arg": arg})
    if reject:
        names = ["EXAMPLE"] if reject == "okx_perp" else ["EXAMPLE-SWAP", "BTC-USDT"]
        assert args == [{"channel": "custom", "instId": name} for name in names]
        # A bracket in the error message must not hide a later event field.
        send(peer, {"msg": "rejected [custom]", "event": "error"})
        return reject
    if args[0]["instId"] == "BTC-USDT-SWAP":
        assert args == [{"channel": "books", "instId": "BTC-USDT-SWAP"}]
        return "okx_perp"
    assert args == [{"channel": channel, "instId": name} for name in ("ETH-USDT", "BTC-USDT")
                    for channel in ("books", "tickers", "trades")]
    return "okx_spot"


def subscribe_deribit(peer, request, reject):
    assert request["jsonrpc"] == "2.0" and request["id"] == 1 and request["method"] == "public/subscribe", request
    topics = request["params"]["channels"]
    if "book.BTC-PERPETUAL.100ms" in topics:
        assert sorted(topics) == ["book.BTC-PERPETUAL.100ms", "trades.BTC-PERPETUAL.100ms"], request
        exchange = "deribit_perp"
    else:
        assert sorted(topics) == [f"{channel}.{name}.100ms" for channel in ("book", "ticker", "trades")
                                  for name in ("BTC_USDT", "ETH_USDT")], request
        exchange = "deribit_spot"

    reply = {"jsonrpc": "2.0", "id": request["id"]}
    if reject == "deribit_spot":
        reply["error"] = {"code": -32602, "message": "rejected subscription"}
    else:
        # Deribit can acknowledge topics in a different order. Missing topics must fail the feed.
        reply["result"] = topics[1:] if reject == "deribit_perp" else topics[::-1]
    send(peer, reply)
    return exchange


def book(peer, symbol, price, action="snapshot"):
    arg = {"channel": "books"}
    if symbol is not None:
        arg["instId"] = symbol
    send(peer, {"arg": arg, "action": action,
                "data": [{"ts": "123", "bids": [[str(price), "2"]], "asks": [["110", "3"]]}]})


def deribit_data(spot, perp):
    def notify(peer, channel, data):
        send(peer, {"jsonrpc": "2.0", "method": "subscription", "params": {"channel": channel, "data": data}})

    for peer, symbol, price, change_id in ((spot, "BTC_USDT", 120, 101), (perp, "BTC-PERPETUAL", 130, 201),
                                           (spot, "ETH_USDT", 60, 301)):
        notify(peer, f"book.{symbol}.100ms",
               {"timestamp": 123, "type": "snapshot", "instrument_name": symbol, "change_id": change_id,
                "bids": [["new", price, 2]], "asks": [["new", price + 1, 3]]})
    # Revisit the first symbol after updating the second. Book state and sequence numbers are per instrument.
    notify(spot, "book.BTC_USDT.100ms",
           {"timestamp": 124, "type": "change", "instrument_name": "BTC_USDT", "change_id": 104,
            "prev_change_id": 101, "bids": [["change", 120, 5]], "asks": []})
    notify(spot, "ticker.ETH_USDT.100ms",
           {"timestamp": 125, "instrument_name": "ETH_USDT", "best_bid_price": 60, "best_bid_amount": 2,
            "best_ask_price": 61, "best_ask_amount": 3})
    notify(perp, "trades.BTC-PERPETUAL.100ms",
           [{"timestamp": 126, "instrument_name": "BTC-PERPETUAL", "trade_id": "42", "direction": "sell",
             "price": 130, "amount": 20}])


def normalize_output(output):
    # Check both timestamps, then normalize them for comparison with the replay printer.
    def normalize_header(match):
        utc, symbol, event, micros = match.groups()
        assert int(micros) > 0, match.group()
        assert utc == utc_timestamp(int(micros)), match.group()
        return f"{utc_timestamp(0)} {symbol} {event} 0 "

    return re.sub(r"^(\S+ \S+) (\S+) (finish_ob_update|ticker|trade) (\d+) ", normalize_header,
                  output, flags=re.MULTILINE)


def check_output(output):
    normalized = normalize_output(output)
    # Connections can deliver events in any order.
    assert output.count(" finish_ob_update ") == 9, output
    for symbol, ask, bids in (
        ("okx_spot.BTC-USDT", 110, [(100, 2)]),
        ("okx_perp.BTC-USDT-SWAP", 110, [(90, 2)]),
        ("okx_perp.BTC-USDT-SWAP", 110, [(91, 2), (90, 2)]),
        ("okx_spot.ETH-USDT", 110, [(80, 2)]),
        ("okx_spot.BTC-USDT", 110, [(101, 2), (100, 2)]),
        ("deribit_spot.BTC_USDT", 121, [(120, 2)]),
        ("deribit_spot.ETH_USDT", 61, [(60, 2)]),
        ("deribit_perp.BTC-PERPETUAL", 131, [(130, 2)]),
        ("deribit_spot.BTC_USDT", 121, [(120, 5)]),
    ):
        rows = expected_book(0, symbol, ask - bids[0][0], asks=[(ask, 3)], bids=bids, price_places=0, size_places=0)
        assert "\n".join(rows) + "\n" in normalized, output
    for event in ("okx_spot.ETH-USDT ticker 0 bid=70:2 ask=71:3",
                  "okx_spot.BTC-USDT trade 0 id=7 side=buy level=101:4",
                  "deribit_spot.ETH_USDT ticker 0 bid=60:2 ask=61:3",
                  "deribit_perp.BTC-PERPETUAL trade 0 id=42 side=sell level=130:20"):
        assert f"{utc_timestamp(0)} {event}\n" in normalized, output


def tls_context(root, openssl):
    key, cert = root / "key.pem", root / "cert.pem"
    subprocess.run([openssl, "req", "-x509", "-newkey", "rsa:2048", "-noenc", "-keyout", key,
                    "-out", cert, "-days", "1", "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost"],
                   check=True, capture_output=True)
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(cert, key)
    return tls


def start_feeder(stack, feeder, root, config):
    listener = stack.enter_context(socket.socket())
    listener.bind(("127.0.0.1", 0))
    listener.settimeout(6)
    listener.listen()
    endpoint = f"wss://localhost:{listener.getsockname()[1]}/public"
    for exchange, feed in config["feed_handler"].items():
        feed.setdefault("connection", {})["endpoint"] = f"{endpoint}/{exchange}"
    path = root / "live_feeder.json"
    path.write_text(json.dumps(config))
    env = dict(os.environ, SSL_CERT_FILE=str(root / "cert.pem"))
    client = stack.enter_context(subprocess.Popen([feeder, "--config", path], env=env,
                                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True))
    stack.callback(client.kill)
    return client, listener


def run_case(feeder, root, tls, reject=None):
    with ExitStack() as stack:
        symbols = ("okx_perp.BTC-USDT-SWAP", "okx_spot.ETH-USDT", "okx_spot.BTC-USDT",
                   "deribit_spot.BTC_USDT", "deribit_perp.BTC-PERPETUAL", "deribit_spot.ETH_USDT")
        config = {
            "app_control": {"health_check_period_msec": 30, "exit_after_sec": 10},
            "instruments": [{"symbol": symbol, "lot_size": 1, "tick_size": 1, "min_ord_size": 1}
                            for symbol in symbols],
            "feed_handler": {
                "okx_spot": {"connection": {"heartbeat_sec": 1}},
                "okx_perp": {"connection": {"heartbeat_sec": 0}, "channels": ["books"]},
                "deribit_spot": {},
                "deribit_perp": {"channels": ["book", "trades"]},
            },
        }
        if reject:
            config["feed_handler"] = {reject: config["feed_handler"][reject]}
        if reject in ("okx_spot", "okx_perp"):
            config["feed_handler"][reject]["channels"] = ["custom"]
            # The instrument's exchange selects its subscriber regardless of the name.
            config["instruments"][0]["symbol"] = "okx_perp.EXAMPLE"
            config["instruments"][1]["symbol"] = "okx_spot.EXAMPLE-SWAP"
        client, listener = start_feeder(stack, feeder, root, config)
        peers = {}
        for _ in config["feed_handler"]:
            exchange, request, peer = accept_subscription(stack, listener, tls)
            subscribe = subscribe_deribit if "jsonrpc" in request else subscribe_okx
            subscribed = subscribe(peer, request, reject)
            assert subscribed == exchange
            peers[exchange] = peer
        assert peers.keys() == config["feed_handler"].keys(), peers
        if reject:
            output, _ = client.communicate(timeout=4)
            expected_error = "incomplete" if reject == "deribit_perp" else "rejected"
            assert client.returncode == 1 and expected_error in output, output
            return

        spot, perp = peers["okx_spot"], peers["okx_perp"]
        book(spot, "BTC-USDT", 100)
        book(perp, "BTC-USDT-SWAP", 90)
        deribit_data(peers["deribit_spot"], peers["deribit_perp"])
        book(spot, "ETH-USDT", 80)
        # Only the single-symbol connection can route an update without instId.
        book(perp, None, 91, "update")
        book(spot, None, 41, "update")
        book(spot, "BTC-USDT-SWAP", 42)  # Wrong connection must never update either book.
        # Neither a row's instId nor the last selected instrument can stand in for arg.instId.
        send(spot, {"arg": {"channel": "books"}, "action": "update",
                    "data": [{"instId": "BTC-USDT", "ts": "123", "bids": [["43", "2"]], "asks": []}]})
        book(spot, 123, 44)
        send(spot, {"arg": {"channel": "books", "other": {"instId": "BTC-USDT"}}, "action": "update",
                    "data": [{"ts": "123", "bids": [["45", "2"]], "asks": []}]})
        book(spot, "BTC-USDT", 101, "update")
        send(spot, {"arg": {"channel": "tickers", "instId": "ETH-USDT"},
                    "data": [{"ts": "124", "bidPx": "70", "bidSz": "2", "askPx": "71", "askSz": "3"}]})
        # A trade partway through the one-second idle period must postpone the first ping.
        assert not spot.pending() and not select.select([spot], [], [], 0.6)[0]
        # arg can follow data. Only its instrument applies to the whole message.
        send(spot, '{"data":[{"instId":"ETH-USDT","ts":"125","px":"101","sz":"4","side":"buy","tradeId":"7"}],'
                   '"arg":{"instId":"BTC-USDT","channel":"trades"}}')
        assert not spot.pending() and not select.select([spot], [], [], 0.6)[0], "ping before a full idle period"
        assert read_text(spot) == b"ping"
        send(spot, "pong")
        # The second ping requires a successful pong and a rearmed timer.
        assert read_text(spot) == b"ping"
        assert not perp.pending() and not select.select([perp], [], [], 0)[0], "unexpected traffic with heartbeat_sec=0"
        client.send_signal(signal.SIGINT)
        output, _ = client.communicate(timeout=4)
        assert client.returncode == 0, output
        check_output(output)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        tls = tls_context(root, sys.argv[2])
        run_case(sys.argv[1], root, tls)
        run_case(sys.argv[1], root, tls, reject="okx_spot")
        run_case(sys.argv[1], root, tls, reject="okx_perp")
        run_case(sys.argv[1], root, tls, reject="deribit_spot")
        run_case(sys.argv[1], root, tls, reject="deribit_perp")
