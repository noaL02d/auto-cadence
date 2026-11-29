#!/usr/bin/env python3
"""Generate a minimal two-net SPECCTRA DSN for the via-vs-detour experiment.

Geometry:
  - N1: U1-1 (100, 400) to U2-1 (900, 400), through-hole pads on L1/L2.
  - N2: a copper wall at x=500, built as two pins on one tall L1-only pad.
        Both pins share the pad, so N2 is already connected and the router
        leaves it alone; the copper blocks N1 on L1 only.
  - L2 is free, so N1 can either detour around the wall on L1 or drop to L2
    with two vias and cross underneath.

The wall height is the swept variable.  At some height the router should
switch from "detour" to "two vias".  That switch point is the measurement.
"""

import argparse
from pathlib import Path


TEMPLATE = """(PCB micro
 (resolution mil 10)
 (unit mil)
 (structure
  (boundary
   (rect pcb 0 0 1000 800)
  )
  (layer L1 (type signal))
  (layer L2 (type signal))
  (via VIA)
  (rule
   (width 6)
   (clearance 6)
  )
 )
 (placement
  (unit mil)
  (component IMG
   (place U1 100 400 front 0)
   (place U2 900 400 front 0)
  )
  (component OBSIMG
   (place OBS 500 400 front 0)
  )
 )
 (library
  (image IMG
   (pin PAD1 1 0 0)
  )
  (image OBSIMG
   (pin WALL 1 0 -{half})
   (pin WALL 2 0 {half})
  )
  (padstack PAD1
   (shape (circ L1 24))
  )
  (padstack WALL
   (shape (rect L1 -30 -{half} 30 {half}))
  )
  (padstack VIA
   (shape (circ L1 12))
   (shape (circ L2 12))
  )
 )
 (network
  (net N1
   (pins U1-1 U2-1)
  )
  (net N2
   (pins OBS-1 OBS-2)
  )
 )
)
"""


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--height", type=float, required=True, help="wall height in mil")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    text = TEMPLATE.format(half=args.height / 2.0)
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(text, encoding="utf-8")
    print(out)


if __name__ == "__main__":
    main()

