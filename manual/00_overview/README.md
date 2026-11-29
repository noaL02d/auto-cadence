# 总览与阅读方式

本手册把本机 `Cadence OrCAD X and Allegro X 25.1` 当作一套“可调用的设计系统”来写，而不是只做产品介绍。每个功能都尽量回答四个问题：

1. 它解决什么问题。
2. 它接受什么设计对象、文件或参数。
3. 它产生什么对象、文件或可见状态。
4. 自动化调用时会在哪里失败，如何留下证据。

## 先看什么

| 目标 | 入口 |
|---|---|
| 快速了解全家桶 | [架构与产品线](architecture.md) |
| 看数据和文件怎么流动 | [数据流](data-flow.md) |
| 查某个功能 | [功能目录](../../catalog/features.csv) 或 HTML 门户 |
| 查编辑器命令 | [命令目录](../../catalog/commands.csv) |
| 查 SKILL 名称 | [SKILL 目录](../../catalog/skill-functions.csv) |
| 查 CLI 工具 | [CLI 目录](../../catalog/cli-tools.csv) |
| 查启动与许可 | [许可与启动门禁](licensing.md) |
| 查实测状态 | [实测矩阵](../../evidence/results.csv) |
| 设计 MCP/批处理 | [自动化](../10_automation/README.md) |

## 本机事实

| 项 | 值 |
|---|---|
| 安装名 | Cadence OrCAD X and Allegro X 25.1 |
| 文件版本 | 25.1-2025 |
| GUI 版本 | 25.1-2025-P001 |
| 安装根 | `D:\software\Cadence\SPB_25.1` |
| 许可环境 | `CDS_LIC_FILE=5280@localhost` |
| 复核时许可端口 | 未监听（2026-11-24） |
| 产品组 | Allegro X、Allegro X EDM/Pulse、APD、OrCAD X、Capture CIS、PSpice |

## 证据标记

- `[实测]`：在本机运行过，能看到窗口、日志或产物。
- `[官网]`：来自 Cadence 公开产品页/公开资料。
- `[本机文档]`：来自安装目录的 batchhelp、tgf、PDF 或样本。
- `[推断]`：由命名、帮助或对象结构推导，未完成独立验证。
- `indexed`：已进入索引，尚不等于功能已验证。
- `blocked`：当前环境或输入不足，保留原始错误。

## 重要边界

本机没有 Virtuoso、Innovus、Spectre 等 IC 设计产品；本书不把它们写成“本机可用”。也不通过修改 license 文件、绕过校验或猜测未公开参数来制造“成功”。
