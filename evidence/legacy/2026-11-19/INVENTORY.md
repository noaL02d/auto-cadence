# 组件盘点

## 深测对象

| 组件 | 可执行文件 | 作用 | 本次结论 |
|---|---|---|---|
| PCB Editor | `tools\bin\allegro.exe` | 板级布局布线 | SKILL + 制造导出全部跑通 |
| APD | `tools\bin\apd.exe` | 封装/基板设计 | 启动 APD 模式，封装对象可读 |
| Sigrity Aurora | `tools\bin\aurora.exe` | 板级 SI/PI 一体化分析 | 启动成功，13 个工作流可枚举，未求解 |

## 只做盘点

| 组件 | 可执行文件 | 作用 |
|---|---|---|
| OrCAD X PCB Presto | `tools\bin\orcadx.exe` | 轻量化 PCB 设计入口 |
| Allegro X Library Creator | `tools\lcclient\bin\libcreator.exe` | 建库 |
| PCB DB Doctor | `tools\bin\dbdoctor_ui.exe` | 数据库体检/修复 |
| Sigrity SystemSI | `tools\bin\SystemSI.exe` | 系统级串行链路分析 |
| Sigrity SystemPI | `tools\bin\SystemPI.exe` | 系统级电源完整性 |
| Sigrity Topology Workbench | `tools\bin\TopWb.exe` | 拓扑编辑与前仿真 |
| PCB Editor Viewer | `tools\bin\allegro_free_viewer.exe` | 只读查看器 |
| Cadence Doc Assistant | `tools\cda\bin\cda.exe` | 本地文档浏览器 |

## 自动化辅助可执行文件

| 文件 | 作用 | 实测 |
|---|---|---|
| `ipc2581_out.exe` | Allegro → IPC-2581 | 通过，24 KB 输出 |
| `extracta.exe` | 逻辑视图/网表提取 | 通过，25 KB XML |
| `artwork.exe` | Gerber 光绘 | 通过，4 层 |
| `nctape.exe` | 钻孔（Excellon） | 通过，480 孔 |
| `allegro_batch.exe` | 批处理包装 | 受 license 限制 |
| `allegro_sendcmd.exe` | 向运行实例发命令 | 可运行，但命令未进入目标会话 |
| `ipc2581_in.exe` / `ipc356_out.exe` / `brd2dml.exe` / `pcb3d.exe` | 导入与转换 | 未测 |

## 自带文档集（离线）

`doc\` 下与 PCB 相关的一手资料：

- `algcmdref`：Allegro 命令参考（.tgf 索引，184 KB）
- `skillide`：SKILL 开发环境说明
- `sip`、`specctra`、`sigxp`、`topxp`：封装、布线器、信号分析
- `orcadxPrestoPN`、`XAI_UG`：Presto 与 AI 相关更新说明
- `share\pcb\batchhelp\`：**命令行工具的权威用法**，含 `allegro.txt`、`apd.txt`、`artwork.txt`、`extracta.txt`、`ipc2581_out.txt`、`nctape.txt`

`share\pcb\batchhelp\apd.txt` 末尾直接列出了 APD 的 license 产品与选项：

```text
SIP4150 Allegro X Advanced Package Designer
SIP4160 Allegro X SiP Layout Bundle
SIP226  SiP Layout Option      SIP230 Silicon Layout Option
SIP231  APD RF Layout Option   SIP4170 Integrity 3D-IC Option
PA5920  Sigrity Aurora IC Package Analysis
```

## 自带样本

| 文件 | 大小 | 用途 |
|---|---|---|
| `share\pcb\examples\board_design\cds_routed.brd` | 846 KB | 主样本：59 器件 / 110 网络 / 4 层 |
| `share\pcb\examples\board_design\Cadence_Demo.brd` | 13.6 MB | 复杂演示板 |
| `tools\capture\samples\PCB-Layout\FullAdder\apd\fulladd_placed_swp.mcm` | 444 KB | APD 封装样本（4 个门电路，已布局布线） |
| `tools\capture\samples\PCB-Layout\FullAdder\allegro\fulladd.brd` | 289 KB | 小型板（用于快速回归） |
| `share\pcb\toolbox\getting_started\panelization\sip_context\panel_start.sip` | — | SiP 拼板 |

> 注意：APD 样本必须整目录拷贝。只拷 `.mcm` 会因找不到原工程路径而打开空画布——这是本次实测踩到的坑。
