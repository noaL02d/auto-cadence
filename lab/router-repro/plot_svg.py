#!/usr/bin/env python3
"""Draw a readable SVG summary from metrics.csv (stdlib only)."""

import argparse
import csv
from pathlib import Path

W, H = 960, 900
PAPER, INK, MUTED, GRID = "#ffffff", "#243b53", "#627d98", "#dfe7ef"
SERIES = ["#2f6fb3", "#0f766e", "#b45309"]


def load(path):
    with open(path, newline="", encoding="utf-8-sig") as f:
        rows = list(csv.DictReader(f))
    for r in rows:
        for k in ("route_budget", "route_second", "clean_count", "height",
                  "completion", "total_vias", "routed_length", "pass_count",
                  "fail_total", "max_pass_vias"):
            try:
                r[k] = float(r[k]) if r.get(k) not in ("", None) else None
            except ValueError:
                r[k] = None
    return rows


def panel(rows, x, y, w, h, xkey, ykey, title, xlabel, ylabel, fmt="{:g}", color=SERIES[0]):
    out = [
        f'<text x="{x}" y="{y-10}" font-size="13" fill="{INK}">{title}</text>',
        f'<line x1="{x}" y1="{y+h}" x2="{x+w}" y2="{y+h}" stroke="{MUTED}" stroke-width="1"/>',
        f'<line x1="{x}" y1="{y}" x2="{x}" y2="{y+h}" stroke="{MUTED}" stroke-width="1"/>',
        f'<text x="{x+w/2}" y="{y+h+28}" font-size="10" fill="{MUTED}" text-anchor="middle">{xlabel}</text>',
        f'<text x="{x-8}" y="{y+h/2}" font-size="10" fill="{MUTED}" text-anchor="middle" transform="rotate(-90 {x-8} {y+h/2})">{ylabel}</text>',
    ]
    pts = [r for r in rows if r.get(xkey) is not None and r.get(ykey) is not None]
    if not pts:
        out.append(f'<text x="{x+w/2}" y="{y+h/2}" font-size="11" fill="{MUTED}" text-anchor="middle">no data</text>')
        return out
    xs = [r[xkey] for r in pts]
    ys = [r[ykey] for r in pts]
    xmin, xmax = min(xs), max(xs)
    if xmax == xmin:
        xmax = xmin + 1
    ymin, ymax = min(ys), max(ys)
    if ymax == ymin:
        pad = max(abs(ymax) * 0.1, 1)
        ymin, ymax = ymin - pad, ymax + pad
    else:
        pad = (ymax - ymin) * 0.12
        ymin, ymax = ymin - pad, ymax + pad

    def px(v):
        return x + (v - xmin) / (xmax - xmin) * w

    def py(v):
        return y + h - (v - ymin) / (ymax - ymin) * h

    for i in range(1, 4):
        yy = y + h * i / 4
        out.append(f'<line x1="{x}" y1="{yy:.1f}" x2="{x+w}" y2="{yy:.1f}" stroke="{GRID}" stroke-width="1"/>')
    d = " ".join(f"{px(r[xkey]):.1f},{py(r[ykey]):.1f}" for r in pts)
    out.append(f'<polyline points="{d}" fill="none" stroke="{color}" stroke-width="2"/>')
    last = None
    for r in pts:
        cx, cy = px(r[xkey]), py(r[ykey])
        out.append(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="3" fill="{color}"/>')
        label = fmt.format(r[ykey])
        if label != last:
            out.append(f'<text x="{cx:.1f}" y="{cy-7:.1f}" font-size="9" fill="{MUTED}" text-anchor="middle">{label}</text>')
            last = label
    for v in (min(xs), max(xs)):
        out.append(f'<text x="{px(v):.1f}" y="{y+h+14}" font-size="9" fill="{MUTED}" text-anchor="middle">{v:g}</text>')
    return out


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--csv", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    rows = load(args.csv)
    sweep = [r for r in rows if r["mode"] == "sweep"]
    micro = [r for r in rows if r["mode"] == "micro"]
    out = [
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="100%" role="img" aria-label="Cadence router measurements">',
        f'<rect width="{W}" height="{H}" fill="{PAPER}"/>',
    ]
    out += panel(
        [r for r in sweep if (r.get("config") or "").startswith("route")],
        70, 70, 360, 200, "route_budget", "pass_count",
        "Route budget → passes actually used", "route budget", "passes", "{:g}", SERIES[0],
    )
    out += panel(
        [r for r in sweep if (r.get("config") or "").startswith("clean")],
        540, 70, 360, 200, "clean_count", "total_vias",
        "Clean count → final vias", "clean count", "vias", "{:g}", SERIES[1],
    )
    out += panel(
        [r for r in sweep if (r.get("config") or "").startswith("clean")],
        70, 350, 360, 200, "clean_count", "routed_length",
        "Clean count → routed length", "clean count", "mil", "{:.0f}", SERIES[2],
    )
    out += panel(
        [r for r in sweep if (r.get("config") or "").startswith("r25m")],
        540, 350, 360, 200, "route_second", "total_vias",
        "route 25 M → final vias", "M", "vias", "{:g}", SERIES[1],
    )
    out += panel(
        micro, 70, 630, 360, 200, "height", "routed_length",
        "Micro: wall height → routed length", "height (mil)", "mil", "{:.0f}", SERIES[0],
    )
    out += panel(
        micro, 540, 630, 360, 200, "height", "total_vias",
        "Micro: wall height → final vias", "height (mil)", "vias", "{:g}", SERIES[1],
    )
    out.append(f'<text x="70" y="872" font-size="10" fill="{MUTED}">Each panel uses its own y-scale. Micro switch is between 250 and 260 mil.</text>')
    out.append("</svg>")
    path = Path(args.out)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(out), encoding="utf-8")
    print(path)


if __name__ == "__main__":
    main()
