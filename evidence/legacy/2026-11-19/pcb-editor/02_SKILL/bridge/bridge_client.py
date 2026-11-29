"""Send one SKILL expression to a running Allegro and print the result.

    python bridge_client.py "length (axlDBGetDesign)->components"
    python bridge_client.py --ping
"""

import socket
import sys

HOST, PORT = "127.0.0.1", 9030


def call(expr: str, timeout: float = 30.0) -> str:
    with socket.create_connection((HOST, PORT), timeout=5.0) as s:
        s.sendall((expr + "\n").encode("utf-8"))
        s.settimeout(timeout)
        buf = b""
        while not buf.endswith(b"\n"):
            chunk = s.recv(65536)
            if not chunk:
                break
            buf += chunk
    return buf.decode("utf-8", "replace").rstrip("\n")


def main() -> int:
    if len(sys.argv) > 1 and sys.argv[1] == "--ping":
        print(call('"pong"'))
        return 0
    expr = " ".join(sys.argv[1:]) or "1+1"
    out = call(expr)
    print(out)
    return 0 if not out.startswith("ERROR") else 1


if __name__ == "__main__":
    raise SystemExit(main())
