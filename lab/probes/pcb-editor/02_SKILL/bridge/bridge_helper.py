"""TCP side of the Allegro SKILL bridge.

Started by SKILL via ipcBeginProcess. Owns the socket; talks to Allegro over
stdin/stdout. One line in, one line out.
"""

import queue
import socket
import sys
import threading

HOST = "127.0.0.1"
RESPONSE_TIMEOUT = 30.0


def stdin_reader(q: "queue.Queue[str | None]") -> None:
    while True:
        line = sys.stdin.readline()
        if not line:
            q.put(None)
            return
        q.put(line)


def main() -> int:
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 9030
    q: "queue.Queue[str | None]" = queue.Queue()
    threading.Thread(target=stdin_reader, args=(q,), daemon=True).start()

    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((HOST, port))
    srv.listen(4)
    print(f"bridge helper listening on {HOST}:{port}", file=sys.stderr, flush=True)

    while True:
        conn, _ = srv.accept()
        with conn:
            conn.settimeout(None)
            stream = conn.makefile("rwb", buffering=0)
            while True:
                raw = stream.readline()
                if not raw:
                    break
                expr = raw.decode("utf-8", "replace").strip()
                if not expr:
                    continue
                # ship to SKILL
                sys.stdout.write(expr + "\n")
                sys.stdout.flush()
                try:
                    resp = q.get(timeout=RESPONSE_TIMEOUT)
                except queue.Empty:
                    resp = "ERROR bridge timeout (SKILL did not answer; modal dialog?)\n"
                if resp is None:
                    stream.write(b"ERROR SKILL stdout closed\n")
                    break
                stream.write(resp.encode("utf-8", "replace"))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
