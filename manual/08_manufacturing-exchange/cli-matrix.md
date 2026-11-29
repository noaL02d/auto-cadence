# CLI 全量矩阵

完整机器可读目录：

- [cli-tools.csv](../../catalog/cli-tools.csv)：70 个 batchhelp 主题。
- [commands.csv](../../catalog/commands.csv)：2094 条编辑器命令。
- [applications.csv](../../catalog/applications.csv)：397 个可执行组件。

本轮帮助探针摘要见 [evidence/cli-matrix.md](../../evidence/cli-matrix.md)，原始 stdout/stderr 在 `evidence/runs/cli-help/`。

## 状态说明

`-h` 对部分工具不是帮助参数，会出现 timeout；这不等于工具不可用。真实样本运行以 `evidence/runs/cli-sample-summary.csv` 为准。
