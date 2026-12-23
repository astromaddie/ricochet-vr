#!/usr/bin/env python3
"""Evaluate one JavaScript expression in the Steam client's SharedJSContext on the Frame.

Run on the Frame (frame.sh pipes it over ssh). Steam on a devkit exposes its CEF debugger on
127.0.0.1:8080; this is the same SteamClient API the client's own UI calls, e.g. to rename a
non-Steam shortcut. No third-party modules: a minimal websocket client.

    python3 steam_js.py 'SteamClient.Apps.SetShortcutName(123, "Marathon 2 VR")'
"""
import base64, json, os, socket, struct, sys, urllib.parse, urllib.request


def target():
    with urllib.request.urlopen("http://127.0.0.1:8080/json", timeout=5) as r:
        for t in json.load(r):
            if t.get("title") == "SharedJSContext" and t.get("webSocketDebuggerUrl"):
                return t["webSocketDebuggerUrl"]
    sys.exit("no SharedJSContext in the Steam client's debugger list")


def connect(url):
    u = urllib.parse.urlparse(url)
    s = socket.create_connection((u.hostname, u.port or 80), timeout=10)
    key = base64.b64encode(os.urandom(16)).decode()
    s.sendall((f"GET {u.path} HTTP/1.1\r\nHost: {u.hostname}:{u.port}\r\nUpgrade: websocket\r\n"
               f"Connection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
    head = b""
    while b"\r\n\r\n" not in head:
        chunk = s.recv(1024)
        if not chunk:
            sys.exit("websocket handshake failed")
        head += chunk
    if b" 101 " not in head.split(b"\r\n")[0]:
        sys.exit("websocket handshake refused: " + head.split(b"\r\n")[0].decode())
    return s


def send(s, text):
    data = text.encode()
    mask = os.urandom(4)
    n = len(data)
    header = bytes([0x81]) + (bytes([0x80 | n]) if n < 126 else bytes([0x80 | 126]) + struct.pack(">H", n)
                              if n < 65536 else bytes([0x80 | 127]) + struct.pack(">Q", n))
    s.sendall(header + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(data)))


def exact(s, n):
    out = b""
    while len(out) < n:
        chunk = s.recv(n - len(out))
        if not chunk:
            sys.exit("connection closed")
        out += chunk
    return out


def receive(s):
    b0, b1 = exact(s, 2)
    n = b1 & 0x7F
    if n == 126:
        n = struct.unpack(">H", exact(s, 2))[0]
    elif n == 127:
        n = struct.unpack(">Q", exact(s, 8))[0]
    payload = exact(s, n)
    return b0 & 0x0F, payload


def evaluate(expression):
    s = connect(target())
    send(s, json.dumps({"id": 1, "method": "Runtime.evaluate",
                        "params": {"expression": expression, "awaitPromise": True, "returnByValue": True}}))
    while True:
        op, payload = receive(s)
        if op == 1:
            msg = json.loads(payload)
            if msg.get("id") == 1:
                return msg


if __name__ == "__main__":
    result = evaluate(sys.argv[1])
    print(json.dumps(result.get("result", result)))
    sys.exit(1 if "exceptionDetails" in result.get("result", {}) or "error" in result else 0)
