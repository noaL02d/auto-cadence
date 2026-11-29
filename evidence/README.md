# 证据目录

| 位置 | 内容 |
|---|---|
| `results.csv` | 统一实测矩阵 |
| `cli-matrix.md` | CLI 帮助与样本运行摘要 |
| `gui-smoke.md` | GUI 冒烟/产品选择/许可错误 |
| `runs/cli-*` | 本次 CLI 样本运行 |
| `runs/cli-help` | 全量 `-h` 探针 |
| `screenshots/` | 历史 GUI 截图 |
| `sources/` | 官网与本机来源记录 |
| `legacy/2026-11-19/` | 旧版报告、脚本、截图与原始实验 |

## 读证据的顺序

先读 `results.csv` 的状态，再打开对应 run 的 stdout/stderr/产物。不要只看截图或只看退出码。
