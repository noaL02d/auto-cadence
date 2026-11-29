"""Round-trip demo: read objects, then create+delete a text, over TCP 9030."""

import json
import time
from pathlib import Path

from bridge_client import call

OUT = Path(__file__).resolve().parent / "out" / "bridge_demo.json"

CASES = [
    ("ping", '"pong"'),
    ("version_id", "axlVersionIdGet()"),
    ("components", "(length (axlDBGetDesign)->components)"),
    ("nets", "(length (axlDBGetDesign)->nets)"),
    ("drc", "axlDRCGetCount()"),
    ("first_component", "(car (axlDBGetDesign)->components)->name"),
    ("unknown_property", "(axlDBGetDesign)->texts"),
    ("create_text", '(axlDBCreateText "CDX_BRIDGE_DEMO" 50:50 "2" "BOARD GEOMETRY/SILKSCREEN_TOP")'),
    ("delete_text", '(axlDeleteObject (car (axlDBCreateText "CDX_BRIDGE_TMP" 60:60 "2" "BOARD GEOMETRY/SILKSCREEN_TOP")))'),
    ("bad_expr", "(1 + "),
]


def main() -> int:
    rows = []
    for name, expr in CASES:
        t0 = time.time()
        try:
            result = call(expr)
            ok = not result.startswith("ERROR")
        except OSError as exc:
            result, ok = f"CONNECT ERROR {exc}", False
        rows.append({
            "case": name,
            "expr": expr,
            "result": result,
            "ok": ok,
            "ms": round((time.time() - t0) * 1000),
        })
        print(f"{'OK ' if ok else 'ERR'} {name:<18} {result[:90]}")
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps(rows, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"\nwrote {OUT}")
    return 0 if all(r["ok"] for r in rows if r["case"] != "bad_expr") else 1


if __name__ == "__main__":
    raise SystemExit(main())
