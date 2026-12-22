# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

"""Run the live feeder against two local TLS WebSockets. No OKX account or network access is needed."""

import base64
import hashlib
import json
import os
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
    payload = (message if isinstance(message, str) else json.dumps(message)).encode()
    length = bytes([len(payload)]) if len(payload) < 126 else b"\x7e" + struct.pack("!H", len(payload))
    peer.sendall(b"\x81" + length + payload)


def subscribe(stack, listener, tls):
    raw, _ = listener.accept()
    raw.settimeout(6)
    peer = stack.enter_context(tls.wrap_socket(raw, server_side=True))
    request = bytearray()
    while not request.endswith(b"\r\n\r\n"):
        request.extend(read_exact(peer, 1))
    lines = request.decode().splitlines()
    assert lines[0] == "GET /public HTTP/1.1"
    key = next(line.split(": ")[1] for line in lines if line.lower().startswith("sec-websocket-key:"))
    accept = base64.b64encode(hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest())
    peer.sendall(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                 b"Sec-WebSocket-Accept: " + accept + b"\r\n\r\n")
    request = json.loads(read_text(peer))
    assert request["op"] == "subscribe"
    for arg in request["args"]:
        send(peer, {"event": "subscribe", "arg": arg})
    return request["args"], peer


def book(peer, symbol, price, action="snapshot"):
    arg = {"channel": "books"}
    if symbol is not None:
        arg["instId"] = symbol
    send(peer, {"arg": arg, "action": action,
                "data": [{"ts": "123", "bids": [[str(price), "2"]], "asks": [["110", "3"]]}]})


def run_case(feeder, root, tls, reject=None):
    with ExitStack() as stack:
        listener = stack.enter_context(socket.socket())
        listener.bind(("127.0.0.1", 0))
        listener.settimeout(6)
        listener.listen()
        endpoint = f"wss://localhost:{listener.getsockname()[1]}/public"
        config = {
            "app_control": {"health_check_period_msec": 30, "exit_after_sec": 10},
            "instruments": [{"symbol": symbol, "lot_size": 1, "tick_size": 1, "min_ord_size": 1}
                            for symbol in ("okx_perp.BTC-USDT-SWAP", "okx_spot.ETH-USDT", "okx_spot.BTC-USDT")],
            "feed_handler": {
                "okx_spot": {"connection": {"endpoint": endpoint, "heartbeat_sec": 1}},
                "okx_perp": {"connection": {"endpoint": endpoint, "heartbeat_sec": 0}, "channels": ["books"]},
            },
        }
        if reject:
            config["feed_handler"] = {reject: config["feed_handler"][reject]}
            config["feed_handler"][reject]["channels"] = ["custom"]
            # The instrument's exchange selects its subscriber regardless of the name.
            config["instruments"][0]["symbol"] = "okx_perp.EXAMPLE"
            config["instruments"][1]["symbol"] = "okx_spot.EXAMPLE-SWAP"
        path = root / "live_feeder.json"
        path.write_text(json.dumps(config))
        env = dict(os.environ, SSL_CERT_FILE=str(root / "cert.pem"))
        client = stack.enter_context(subprocess.Popen([feeder, "--config", path], env=env,
                                                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True))
        stack.callback(client.kill)
        if reject:
            args, peer = subscribe(stack, listener, tls)
            names = ["EXAMPLE"] if reject == "okx_perp" else ["EXAMPLE-SWAP", "BTC-USDT"]
            assert args == [{"channel": "custom", "instId": name} for name in names]
            # A bracket in the error message must not hide a later event field.
            send(peer, {"msg": "rejected [custom]", "event": "error"})
            output, _ = client.communicate(timeout=4)
            assert client.returncode == 1 and "rejected" in output, output
            return

        peers = {}
        for _ in config["feed_handler"]:
            args, peer = subscribe(stack, listener, tls)
            if args[0]["instId"] == "BTC-USDT-SWAP":
                assert args == [{"channel": "books", "instId": "BTC-USDT-SWAP"}]
                peers["okx_perp"] = peer
            else:
                assert args == [{"channel": channel, "instId": name} for name in ("ETH-USDT", "BTC-USDT")
                                for channel in ("books", "tickers", "trades")]
                peers["okx_spot"] = peer

        spot, perp = peers["okx_spot"], peers["okx_perp"]
        book(spot, "BTC-USDT", 100)
        book(perp, "BTC-USDT-SWAP", 90)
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
        assert output.count(" spread:") == 5, output
        for line in ("okx_spot.BTC-USDT spread:10 bids:100:2 asks:110:3",
                     "okx_perp.BTC-USDT-SWAP spread:20 bids:90:2 asks:110:3",
                     "okx_perp.BTC-USDT-SWAP spread:19 bids:91:2|90:2 asks:110:3",
                     "okx_spot.ETH-USDT spread:30 bids:80:2 asks:110:3",
                     "okx_spot.BTC-USDT spread:9 bids:101:2|100:2 asks:110:3",
                     "okx_spot.ETH-USDT ticker bid=70:2 ask=71:3",
                     "okx_spot.BTC-USDT trade id=7 side=buy level=101:4"):
            assert line in output, output


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        key, cert = root / "key.pem", root / "cert.pem"
        subprocess.run([sys.argv[2], "req", "-x509", "-newkey", "rsa:2048", "-noenc", "-keyout", key,
                        "-out", cert, "-days", "1", "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost"],
                       check=True, capture_output=True)
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.load_cert_chain(cert, key)
        run_case(sys.argv[1], root, tls)
        run_case(sys.argv[1], root, tls, reject="okx_spot")
        run_case(sys.argv[1], root, tls, reject="okx_perp")
