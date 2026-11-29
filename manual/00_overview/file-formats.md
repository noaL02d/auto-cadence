# 文件格式地图

| 扩展名 | 用途 | 生产/消费方 | 关键注意 |
|---|---|---|---|
| `.brd` | Allegro PCB 数据库 | PCB Editor、CLI | 二进制数据库，不能按文本编辑 |
| `.mcm` / `.sip` | APD/SiP 封装数据库 | APD/SiP | 依赖同目录工程和库 |
| `.dsn` | Capture 原理图数据库 | Capture | 与 SPECCTRA `.dsn` 同名不同格式 |
| `.opj` | OrCAD 工程 | Capture/PSpice | 工程路径和依赖要一起移动 |
| `.dra/.psm/.pad` | 符号、封装、焊盘栈 | PCB/APD/库工具 | 版本与库路径敏感 |
| `.dml` | Sigrity 设计模型 | brd2dml/Sigrity | 不是完整设计数据库 |
| `.dsn` (SPECCTRA) | Router 输入 | PCB Editor → Router | 通过专用导出得到 |
| `.rte/.ses/.wir` | Router 结果/检查点 | Router → PCB | 回灌后重跑 DRC |
| `.art` | Gerber | artwork | 每层一个文件，检查层配置 |
| `.drl` | Excellon 钻孔 | nctape | 检查刀具表、孔数、文件名 |
| `.xml` | IPC-2581 或 extracta | ipc2581_out / extracta | 同名 XML 语义不同 |
| `.ipc` | IPC-356 测试网表 | ipc356_out | 用于裸板测试 |
| `.idx` | IDX 机械交换 | idx_out | 结构/热设计 |
| `.step/.stp` | 3D 交换 | step_out/pcb3d | 单位和器件模型 |
| `.tcfx` | 工艺/约束 | techfile | 导入前做差异审查 |

## 识别原则

先看**谁生产、谁消费、上下文是什么**，再看扩展名。扩展名只能提示格式，不能单独证明语义。例如 `.dsn`、`.xml`、`.log` 在不同产品里有不同含义。

完整机器可读表见 [file-formats.csv](../../catalog/file-formats.csv)。
