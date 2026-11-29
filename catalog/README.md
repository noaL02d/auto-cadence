# 机器目录

这些 CSV/JSON 是手册的单一事实源。Markdown 正文由 `tools/generate_manual.py` 从中生成，HTML 门户再读取 Markdown。

| 文件 | 说明 |
|---|---|
| `products.csv` | 安装产品组 |
| `applications.csv` | 397 个可执行组件 |
| `applications-enriched.csv` | 版本、产品名、公司 |
| `application-hashes.csv` | 代表性组件的 SHA-256 |
| `features.csv` | 103 个功能条目，含输入/输出/注意事项/状态 |
| `commands.csv` | 2094 条编辑器命令 |
| `command-families.csv` | 按前缀聚合的命令族 |
| `skill-functions.csv` | 1207 个 `axl*` 名称 |
| `cli-tools.csv` | 70 个 batchhelp 主题 |
| `ui-menus.csv` | 顶层菜单/功能族 |
| `file-formats.csv` | 文件格式 |
| `licenses.csv` | 观察到产品档位 |
| `runtime-status.csv` | 2026-11-24 GUI 复核状态 |
| `automation.csv` | 功能到 GUI/CLI/SKILL/MCP 路线 |
| `sources.csv` | 官网与本机来源 |
| `coverage.json` | 生成统计 |

## 重要口径

- `indexed` 仅表示已收录，不等于验证。
- `verified` 必须能定位到 `evidence/runs/` 或历史证据。
- `blocked` 必须保留原始错误。
- `skill-functions.csv` 只保证名称来自 PE 字符串，不保证签名。
