# PCB Editor（allegro.exe）

| 项 | 值 |
|---|---|
| 可执行文件 | `D:\software\Cadence\SPB_25.1\tools\bin\allegro.exe` |
| 版本 | 25.1-2025-P001 |
| 主样本 | `..\_shared\samples\cds_routed_25.1.brd`（59 器件 / 110 网络 / 4 层） |

## 路线状态

| 路线 | 状态 | 目录 |
|---|---|---|
| 命令行批处理 | blocked（No licenses available） | [01_CLI](01_CLI/USAGE.md) |
| SKILL 脚本 | verified | [02_SKILL](02_SKILL/USAGE.md) |
| 文件格式 | verified（extracta XML、IPC-2581、Gerber、钻孔） | [03_File_Format](03_File_Format/README.md) |
| 制造输出 | verified | [04_Manufacturing](04_Manufacturing/USAGE.md) |
| 二进制分析 | verified | [05_Binary_RE](05_Binary_RE/README.md) |

## 一句话

能用的是「GUI 会话 + SKILL」，以及四个不签出 license 的转换 CLI；`-nograph -b` 这条传统批处理路线在本机不通。
