# 未深测组件

这些在本机装了、能启动，但本轮没有做接口验证，只登记位置与用途：

| 组件 | 路径 | 用途 |
|---|---|---|
| OrCAD X PCB Presto | `tools\bin\orcadx.exe` | 轻量化 PCB 设计入口 |
| Library Creator | `tools\lcclient\bin\libcreator.exe` | 建库 |
| PCB DB Doctor | `tools\bin\dbdoctor_ui.exe` | 数据库体检 |
| Sigrity SystemSI | `tools\bin\SystemSI.exe` | 串行链路分析 |
| Sigrity SystemPI | `tools\bin\SystemPI.exe` | 系统电源完整性 |
| Sigrity Topology Workbench | `tools\bin\TopWb.exe` | 拓扑编辑 |
| PCB Editor Viewer | `tools\bin\allegro_free_viewer.exe` | 只读查看 |

建议顺序：OrCAD X Presto（看是否复用同一 SKILL 引擎）→ DB Doctor（CLI 化最省事）→ SystemSI/SystemPI（需要工程模板）。
