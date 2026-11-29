# GUI automation verification

Date: 2026-11-27

## Environment

- Cadence SPB 25.1
- Windows display scale: 150% / 144 DPI
- OrCAD X Professional Plus
- Allegro Enterprise PCB Designer

## Results

| Capability | Procedure | Result | Evidence |
|---|---|---|---|
| Window discovery | `cadence-auto gui windows` | Pass | live window metadata |
| OrCAD product selection | UIA list selection + OK | Pass | `gui-orcadx-main.png` |
| OrCAD recent design | OCR locate `design.brd`, double activation | Pass | `gui-orcadx-design.png` |
| Allegro product selection | UIA selection + Select button | Pass | live product dialog |
| Menu read | `gui tree --type MenuItem` | Pass | live menu inventory |
| Menu open | UIA real click and `Alt+mnemonic` fallback | Pass | `gui-allegro-file-menu.png` |
| Submenu click | UIA click `File Viewer...` | Pass | `Select File to View` window |
| OCR popup | OCR active process popups and adjust coordinates | Pass | OCR click of `File Viewer...` |
| OCR click | `gui click-text --text File` | Pass | File menu opened |
| Template match | `TemplateMatch` on toolbar region | Pass | box `89,30,150,32` |
| Feature match | `FeatureMatch` on same region | Pass | box `88,29,150,32` |
| Allegro SKILL | `gui skill --expr "1+1"` | Pass | log output `2` |
| OrCAD Tcl | `gui tcl --text "puts HELLO_CODEX"` | Pass | OCR readback `HELLO_CODEX` |
| Command readback | `gui ocr --text "invalid command"` | Pass | OCR score 0.995 |
| Screenshot | `gui screenshot --out ...` | Pass | multiple PNG artifacts |
| Normalized click | current client-relative `--x/--y` | Pass | OrCAD Command pane focused |

## Notes

- Window-relative and UIA-relative coordinates are recalculated on every call.
- OCR also inspects same-process popup windows because Qt menu popups are separate
  layered windows and are not included in the parent's `PrintWindow` screenshot.
- Large CAD canvases can expose thousands of drawing elements through a third-party
  UI Automation provider. Use a `--type`, `--name`, or OCR selector for latency-sensitive operations.
