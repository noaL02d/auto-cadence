# auto-cadence：Cadence SPB 25.1 全家桶手册与自动化平台

本仓库包含 `Cadence OrCAD X and Allegro X 25.1`（本机 `SPB_25.1`）的功能、输入输出、注意事项与自动化接口手册，以及 `autopilot/` CLI 自动化平台，面向 AI/脚本批量调用 GUI/CLI/SKILL。

## 入口

- [离线 HTML 门户](index.html)
- [总览](manual/00_overview/README.md)
- [功能全量目录](catalog/features.csv)
- [命令全量目录](catalog/commands.csv)
- [SKILL 名称目录](catalog/skill-functions.csv)
- [CLI 工具目录](catalog/cli-tools.csv)
- [实测矩阵](evidence/results.csv)
- [Cadence Autopilot：CLI 自动化平台](autopilot/README.md)

## 覆盖范围

| 章节 | 内容 |
|---|---|
| 01 Capture | 原理图、CIS、ERC、网表、BOM、交叉探测 |
| 02 PSpice | DC/AC/TRAN、噪声、测量、AA、模型 |
| 03 Allegro PCB Editor | 数据模型、叠层、约束、布线、铜皮、高速、DRC、制造 |
| 04 Router | SPECCTRA DSN/DO/RTE/SES、Fanout/Route/Clean |
| 05 APD/SiP | Die、Wirebond、Flip-chip、基板、BGA |
| 06 Sigrity | Aurora、SystemSI/PI/TI、Topology Workbench |
| 07 库与数据 | Padstack、Library Creator、DB Doctor、Viewer、模型工具 |
| 08 制造交换 | Gerber、钻孔、IPC-2581、IPC-356、PDF、IDX、STEP、DML |
| 09 协作/3D | EDM/Pulse、PCB3D、3D Viewer、设计迁移 |
| 10 自动化 | GUI、CLI、SKILL/TCP 桥、自动化接口、并发与安全 |

## Autopilot

`autopilot/` 是 CLI 驱动的共享执行平台：MaaFramework C++ 运行时 + 原生 `CadenceAgent.exe` + C# Core + Workflow/Plugin 运行时。项目不包含自己的图形前端；MCP 为第二阶段。Cadence 产品自身的 GUI 仍可通过 `cadence-auto gui` 自动化。

```powershell
cd autopilot
.\tools\build.ps1 -Test
.\cadence-auto.cmd profile list
```

## 环境事实

- 安装：`D:\software\Cadence\SPB_25.1`
- 文件版本：`25.1-2025`
- GUI 版本：`25.1-2025-P001`
- 产品组：Allegro X、Allegro X EDM and Pulse、APD、OrCAD X、Capture CIS、PSpice
- 许可：`CDS_LIC_FILE=5280@localhost`
- 2026-11-24 复核时许可端口未监听；产品框可枚举，但 Aurora/APD 实际会话报 `No product licenses found`。历史 2026-11-19 成功证据保留在 `evidence/legacy/2026-11-19/`。

## 数据规模

- `catalog/applications.csv`：397 个可执行组件
- `catalog/features.csv`：103 个功能条目
- `catalog/commands.csv`：2094 条编辑器命令
- `catalog/skill-functions.csv`：1207 个 `axl*` 名称
- `catalog/cli-tools.csv`：70 个批处理帮助主题
- `catalog/file-formats.csv`：25 类文件格式

## 目录

```text
cadence/
  README.md
  index.html
  manual/                 中文模块正文
  catalog/                CSV/JSON 机器索引
  evidence/               实测结果、截图、日志、来源、旧证据
  lab/                    可运行探针、批处理、GUI 工具箱、SKILL 桥
  diagrams/               功能架构图
  tools/                  目录生成、CLI 探针、门户生成、链接校验
```

## 证据口径

`verified` 仅表示本机执行并观察到期望结果；`partial`、`blocked`、`review` 和 `indexed` 都有独立含义。详细定义见 [证据方法](manual/00_overview/evidence-method.md)。

所有设计修改测试均使用副本。本目录不修改 license 文件、不绕过授权、不把“窗口打开”写成“功能跑通”。

## 重新生成

```powershell
python tools\build_catalogs.py
pwsh -NoProfile -File tools\probe_cli.ps1
pwsh -NoProfile -File tools\probe_cli.ps1 -SampleRuns
python tools\generate_manual.py
pwsh -NoProfile -File tools\build_portal.ps1
pwsh -NoProfile -File tools\validate_docs.ps1
```
