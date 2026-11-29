# CadenceAgent

Windows-native helper used by `CadenceAuto.Core`:

- `list-windows` / `find-window`
- `capture`
- `click`
- `type`
- `dialog-text`
- `uia-dump`
- `uia-invoke`
- `uia-select`

It intentionally has no Cadence SDK dependency. It uses Win32, UI Automation and GDI+ so GUI, CLI and future MCP share the same native window bridge.
