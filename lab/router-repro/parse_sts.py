#!/usr/bin/env python3
"""Collect final.sts reports (plus meta.json) into metrics.csv."""

import argparse
import csv
import json
import re
from pathlib import Path


ROW_RE = re.compile(
    r"^\|\s*(Fanout|Route|Clean)\s*\|\s*(\d+)\|\s*(\d+)\|\s*(\d+)\|\s*(\d+)\|"
    r"\s*(\d+)\|\s*(\d+)\|"
)


def parse_sts(path: Path) -> dict:
    text = path.read_text(encoding="utf-8", errors="replace")
    out = {}

    m = re.search(r"Nets\s*=\s*(\d+)\s+Connections\s*=\s*(\d+)", text)
    if m:
        out["nets"] = int(m.group(1))
        out["connections"] = int(m.group(2))

    m = re.search(r"Completion\s*=\s*([\d.]+)%\s+Unconnections\s*=\s*(\d+)", text)
    if m:
        out["completion"] = float(m.group(1))
        out["unconnects"] = int(m.group(2))

    m = re.search(r"Total Vias=(\d+)", text)
    if m:
        out["total_vias"] = int(m.group(1))

    m = re.search(r"Routed length=\s*([\d.]+)", text)
    if m:
        out["routed_length"] = float(m.group(1))

    m = re.search(r"Ratio Actual / Manhattan=\s*([\d.]+)", text)
    if m:
        out["ratio"] = float(m.group(1))

    rows = []
    for line in text.splitlines():
        m = ROW_RE.match(line.strip())
        if not m:
            continue
        rows.append(
            {
                "name": m.group(1),
                "no": int(m.group(2)),
                "cross": int(m.group(3)),
                "clear": int(m.group(4)),
                "fail": int(m.group(5)),
                "unrouted": int(m.group(6)),
                "vias": int(m.group(7)),
            }
        )

    route_rows = [r for r in rows if r["name"] == "Route"]
    out["pass_count"] = len(rows)
    out["cross_first"] = route_rows[0]["cross"] + route_rows[0]["clear"] if route_rows else 0
    out["cross_last"] = route_rows[-1]["cross"] + route_rows[-1]["clear"] if route_rows else 0
    out["fail_total"] = sum(r["fail"] for r in rows)
    out["max_pass_vias"] = max((r["vias"] for r in rows), default=0)
    return out


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    root = Path(args.root)
    records = []
    for meta_path in sorted(root.rglob("meta.json")):
        run_dir = meta_path.parent
        sts = run_dir / "final.sts"
        if not sts.exists():
            continue
        meta = json.loads(meta_path.read_text(encoding="utf-8-sig"))
        row = {"mode": meta.get("mode", "")}
        row.update({k: meta.get(k, "") for k in (
            "config", "design", "route_budget", "route_second", "clean_count",
            "run_id", "height", "status", "bestwir_writes", "rte_sha256",
        )})
        row.update(parse_sts(sts))
        if row.get("completion") is not None:
            row["status"] = "ok"
        row["sts_path"] = str(sts)
        records.append(row)

    fields = [
        "mode", "config", "design", "route_budget", "route_second", "clean_count",
        "height", "run_id", "status", "completion", "unconnects", "total_vias",
        "max_pass_vias", "routed_length", "ratio", "pass_count", "cross_first",
        "cross_last", "fail_total", "bestwir_writes", "rte_sha256", "sts_path",
    ]
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open("w", newline="", encoding="utf-8-sig") as f:
        writer = csv.DictWriter(f, fieldnames=fields, extrasaction="ignore")
        writer.writeheader()
        for rec in records:
            writer.writerow(rec)
    print(f"{len(records)} runs -> {out}")


if __name__ == "__main__":
    main()
