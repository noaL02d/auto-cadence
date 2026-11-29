# Sigrity Aurora

| 项 | 值 |
|---|---|
| 可执行文件 | `D:\software\Cadence\SPB_25.1\tools\bin\aurora.exe` |
| 产品选择 | Sigrity Aurora PCB Analysis / Sigrity Aurora PCB Analysis Token (2) |
| 界面 | 与 PCB Editor 同源，多出「分析工作流」面板 |

## 实测

- 启动成功，标题 `Sigrity Aurora PCB Analysis`，版本 25.1-2025-P001。
- 分析工作流下拉框 13 项：

| # | 工作流 | # | 工作流 |
|---|---|---|---|
| 1 | Virtual Proto | 8 | Return Path |
| 2 | Design Setup | 9 | IR Drop |
| 3 | Impedance | 10 | DC Resistance |
| 4 | Coupling | 11 | Power Inductance |
| 5 | Crosstalk | 12 | Thermal |
| 6 | Reflection | 13 | Topology Extraction |
| 7 | — | — | Interconnect Model Extraction |

- Design Setup 面板含：定义材料、定义叠层、识别 DC 网络、设置 Components、设置 XNet、分配差分对、刷新设计数据、保存设计。

## 未完成

没有跑完一次求解（IR Drop / Impedance）。Aurora 未发现公开的命令行批处理入口，
PE 分析显示 `aurora.exe` 只有 43 个导入，是启动器壳。

下一步若要做自动化，方向是：在 GUI 会话里用「分析工作流」面板逐项执行，或用 Sigrity 侧的
自动化解（Tcl/Python）另行调研；不要假设 `aurora.exe` 支持 `-b`。
