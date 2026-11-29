# Cadence SPB 25.1 功能体系

> 版本口径：SPB 25.1-2025（GUI 25.1-2025-P001），安装于 `D:\software\Cadence\SPB_25.1`。
> 能力口径：**每个产品取其最高档 license** 描述；低级 license 只在授权章节记差异。
> 证据标注：`[实测]` 本机跑过或直接读到；`[文档]` 安装自带文档；`[推断]` 由命名/结构推出。
> 本文只做功能梳理，不修改 license、不绕过校验。

## 0. 一句话结构

SPB 25.1 可以看成五条产品线共享一套数据库与约束体系：

```text
OrCAD 前端  →  PSpice 仿真  →  Allegro/OrCAD X 实现  →  Sigrity 分析  →  制造与交换
                                   ↘ APD / SiP 封装 ↗
```

五条线共享：Allegro 数据库（`.brd/.mcm/.sip`）、Constraint Manager、SKILL 脚本、IPC-2581/ODB++/DSN 等交换格式，以及 FlexNet 授权服务。

---

## 1. 产品全景

| 产品线 | 代表产品 | 入口 | 主要输出 |
|---|---|---|---|
| 原理图 / 前端 | OrCAD Capture、Capture CIS、OrCAD X | `Capture.exe`、`orcadx.exe` | `.dsn` 原理图、网表、BOM |
| 模拟 / 混合信号 | PSpice AD、PSpice AA、PSpice Explorer | `pspice.exe`、`pspiceaa.exe` | 波形、蒙特卡洛/灵敏度/优化报告 |
| PCB 实现 | Allegro X PCB Editor、OrCAD X Presto | `allegro.exe`、`orcadx.exe` | `.brd`、Gerber、钻孔、IPC-2581 |
| 自动布线 | Allegro PCB Router（SPECCTRA） | `apr.exe`、`32bit\specctra.exe` | `.rte/.ses`、布线报告 |
| 封装 / 基板 | APD、SiP Layout、RFSiP、3D-IC | `apd.exe` | `.mcm/.sip`、封装基板 |
| 信号 / 电源完整性 | Sigrity Aurora、SystemSI、SystemPI、SystemTI、Topology Workbench | `aurora.exe`、`SystemSI.exe`、`SystemPI.exe`、`TopWb.exe` | S 参数、眼图、PDN 阻抗、报告 |
| 库 / 数据维护 | Library Creator、Padstack Editor、DB Doctor、Viewer | `libcreator.exe`、`dbdoctor_ui.exe`、`allegro_free_viewer.exe` | 库、体检报告、只读视图 |
| 制造 / 交换 | artwork、nctape、ipc2581_out、ipc356_out、pdf_out、idx_out、extracta、brd2dml、techfile、dbstat | `tools\bin\*.exe` | Gerber、Excellon、IPC、PDF、IDX、XML |

### 图集

![SPB 25.1 总览](<D:/work_space/Research/Junchi Yan/cadence/diagrams/spb25-overview.png>)

| 分图 | 内容 |
|---|---|
| [PCB Editor](diagrams/spb25-pcb-editor.drawio) | 数据模型 → 布局/布线/约束/铜皮/等长/DFM → 输出 |
| [封装 / SiP](diagrams/spb25-package-sip.drawio) | Die → 基板 → 键合/凸点 → BGA → 板级 |
| [Router](diagrams/spb25-router.drawio) | Setup → Fanout → Guide → Assign → Route → Push → Clean → Post |
| [Sigrity](diagrams/spb25-sigrity.drawio) | 模型提取 → 拓扑 → 仿真 → 优化 → 报告 |

所有图可编辑（`.drawio`），并导出 PNG/SVG；版式与重生成方法见 [diagrams/README.md](diagrams/README.md)。

---

## 2. 授权体系

### 2.1 授权模型

Cadence 用 FlexNet 的 **feature** 授权。一个产品由若干 feature 组成，启动器做两件事：

1. 向 license 服务查询当前可签出的产品；
2. 弹出“产品选择”框，让用户选一个产品档位（或 token 数）。

因此“产品选择框里的列表”= 当前 license 文件允许的**产品档位**，不是软件全部功能。

| 概念 | 含义 |
|---|---|
| Product code | 产品码，如 `SIP4150`、`PA5920` |
| Feature | 具体可签出的特性名，如 `Allegro_X_Designer_plus` |
| Option | 产品上的附加项，如 `ADV`、`DFM Option`、`HP Option` |
| Token | 浮动授权计数，如 `Token (2)` 表示 2 个并发 token |

### 2.2 各产品启动器的选择项（实测）

**Allegro PCB Editor**（`allegro.exe`，Qt 框，5 项）`[实测]`

1. Allegro Enterprise PCB Designer
2. Allegro X Designer Plus
3. Allegro X Artist
4. Allegro X Designer
5. Allegro X Venture

**OrCAD X / Presto**（`orcadx.exe`，Qt 框，3 项）`[实测]`

1. OrCAD X Standard
2. OrCAD X Professional
3. OrCAD X Professional Plus

**APD**（`apd.exe`，4 项）`[实测]`

1. Allegro X Advanced Package Designer
2. Allegro X APD Layout
3. Allegro X APD Professional
4. Allegro X APD Expert

产品码 `[文档]`：`SIP4150` Advanced Package Designer、`SIP4160` SiP Layout Bundle、`SIP226` SiP Layout Option、`SIP230` Silicon Layout Option、`SIP231` APD RF Layout Option、`SIP4170` Integrity 3D-IC Option、`PA5920` Sigrity Aurora IC Package Analysis。

`allegro.exe` 中还能看到 `PA3100`、`PA3110`、`PA3810`、`PA3850`、`PA5631`、`PA5700`、`PA5750`、`PA5800`、`PA5900` 等 feature 形态 `[实测]`（只说明能力被编进二进制，不代表本机都有授权）。

**Allegro PCB Router**（`specctra.exe`，MFC 框，24 项）`[实测]`

1. Allegro Package Designer L
2. Allegro Package Designer+ with SiP Layout Option
3. SiP Layout Bundle
4. Allegro X SiP Professional
5. Allegro X SiP Expert
6. Cadence SiP Layout XL
7. Allegro PCB Venture
8. Allegro X Venture
9. Allegro Enterprise PCB Designer Suite
10. Allegro PCB Designer II
11. Allegro X Designer Plus
12. Allegro PCB Routing Option with ADV rules
13. Allegro Router Performance Option L
14. Allegro Router Performance Option L with ADV rules
15. Allegro PCB Router 256U L with ADV and DFM Option and HP Option
16. Allegro PCB Router 6U with ADV and DFM Option and HP Option
17. Allegro PCB Artist
18. Allegro X Artist
19. Allegro PCB Artist using Allegro X
20. OrCAD X Professional
21. OrCAD X Professional Plus
22. OrCAD PCB Designer Professional w/PSpice with Allegro Router Auto/Interactive Option - L and Allegro Router Performance Option L
23. OrCAD PCB Designer Professional with Allegro Router Auto/Interactive Option - L and Allegro Router Performance Option L
24. Specctra for OrCAD

**Sigrity Aurora**（`aurora.exe`，2 项）`[实测]`

1. Sigrity Aurora PCB Analysis
2. Sigrity Aurora PCB Analysis Token (2)

**SystemSI / Topology Workbench**（`SystemSI.exe`，12 项）`[实测]`

1. Advanced SI II
2. Advanced SI II Token (6)
3. Advanced IBIS Modeling II
4. Advanced IBIS Modeling II Token (8)
5. Advanced SI
6. Advanced IBIS Modeling
7. Sigrity Enterprise
8. SystemSI - Serial Link Analysis II
9. SystemSI - Parallel Bus Analysis II
10. Sigrity SystemSI Suite
11. Allegro Sigrity Power Aware SI Option
12. Allegro Sigrity System Serial Link Option

**SystemPI**（`SystemPI.exe`，4 项）`[实测]`

1. Advanced PI II
2. Celsius Advanced PTI
3. Sigrity SystemPI Token (6)
4. SystemPI

**Capture / PSpice**：启动时分别弹 `25.1 Capture CIS Product Choices`、`25.1 PSpice AD Product Choices`（MFC 框）`[实测]`；选项随 license 文件变化，本机未逐项记录。

### 2.3 高级 / 低级授权差异

按最高档写能力时，需要知道低级缺什么。典型差异：

| 维度 | 高级档 | 低级档常见限制 |
|---|---|---|
| 层数 / 引脚数 | Router 256U、无限层 | Router 6U、层数/引脚上限 |
| 自动布线 | Auto + Interactive + ADV rules | 仅 Interactive 或仅 fanout |
| DFM / HP | DFM Option、HP Option | 无 DFM 检查、无高性能求解 |
| 高速规则 | Advanced SI/II、ADV rules | 无差分/等长/串扰规则 |
| 多板 / 3D | Enterprise、3D-IC | 单板、无 3D 堆叠 |
| Token | 固定 license | 按 token 并发计费 |

---

## 3. 原理图与前端

### 3.1 OrCAD Capture / Capture CIS `[文档]`

| 项 | 内容 |
|---|---|
| 定位 | 原理图输入、层次设计、网表生成 |
| 入口 | `Capture.exe`；产品选择框 `Capture CIS Product Choices` |
| 核心模块 | 原理图编辑器、层次块、库管理、网表导出、交叉探测 |
| 关键能力 | 器件放置/连线、总线与差分对命名、设计规则检查（电气）、BOM 变体、与 Allegro 交叉选择 |
| 输出 | `.dsn`、网表（Allegro/PSpice/其他）、BOM、PDF |
| 衔接 | 网表 → Allegro PCB Editor；PSpice 模板 → PSpice |

CIS（Component Information System）在 Capture 上增加器件库/供应链/BOM 管理，适合有 PLM 的团队。

### 3.2 OrCAD X / Presto `[文档]`

| 项 | 内容 |
|---|---|
| 定位 | 轻量化 PCB 设计入口，面向快速迭代与团队协作 |
| 入口 | `orcadx.exe`；产品选择 `OrCAD X Standard / Professional / Professional Plus` |
| 核心模块 | 原理图联动、布局、交互布线、约束、制造输出 |
| 关键能力 | 与 Allegro 数据库互通、云端/本地协作、AI 辅助布局（产品定位） |
| 输出 | `.brd` 及标准制造格式 |

Presto 与 Allegro PCB Editor 共用数据库与约束体系，差别主要在交互复杂度、自动化深度和许可档位。

---

## 4. PSpice 系列

### 4.1 PSpice AD `[文档]`

| 项 | 内容 |
|---|---|
| 定位 | 模拟/混合信号电路仿真 |
| 入口 | `pspice.exe`；产品选择 `25.1 PSpice AD Product Choices` |
| 核心模块 | 原理图/网表前端、器件模型库、仿真引擎、波形查看器 |
| 关键能力 | DC/AC/TRAN、噪声、温度扫描、参数扫描、傅里叶、蒙特卡洛（AA） |
| 输出 | `.out`、波形、测量报告 |

### 4.2 PSpice AA / Explorer `[文档]`

| 项 | 内容 |
|---|---|
| 定位 | 高级分析（Advanced Analysis）与结果探索 |
| 入口 | `pspiceaa.exe`、`PSpiceExplorerSrvr.exe` |
| 核心模块 | 灵敏度、优化器、Smoke（应力）、蒙特卡洛/最坏情况、参数化 |
| 关键能力 | 设计中心、Goal/Constraint 优化、良率分析、模型参数提取 |
| 输出 | 优化结果、良率报告、降额检查 |

---

## 5. Allegro X PCB Editor

### 5.1 数据模型

| 对象 | 含义 |
|---|---|
| Design | 一个 `.brd` 数据库 |
| Net / Pin / DRC | 网络、引脚、违规 |
| Cline / Line / Via | 走线、板级线、过孔 |
| Shape | 铜皮/禁止区/动态铜 |
| Constraint | 间距、物理、电气、区域规则 |
| Bundle / Diff Pair / Match Group | 成组走线、差分对、等长组 |

### 5.2 核心模块与关键能力

| 模块 | 关键能力 | 代表命令 `[实测]` |
|---|---|---|
| 布局 | 手动/自动布局、复制布局、引脚交换 | `place_auto_topgrid`、`place_execute`、`quickplace`、`fsp_auto_pinswap` |
| 交互布线 | 单线/总线/差分、推挤、滑动 | `slide`、`flow_slide`、`custom_route`、`zrouter` |
| 自动布线接口 | 调用 Router | `auto_route`、`create_fanout`、`route_priority` |
| 约束 | 间距矩阵、物理/电气规则、区域规则 | `axlCNS*`（73 个函数）、Constraint Manager |
| 铜皮 | 动态/静态铜、挖空、优先级 | `shape_*`、`shape_void_*`、`shape_operations_*` |
| 平滑 | 合并共线、45°、倒角 | `gloss`、`gloss_execute`、`compress_route` |
| 等长 | 蛇形、相位、去调 | `delay_tune`、`phase_tune`、`detune_*` |
| 测试点 | 自动/手动加测试点 | `add_testpoint` |
| DFM / DRC | 在线/批量检查、豁免 | `drc_update`、`batch_drc`、`waive_drc` |
| SKILL | 800+ 个 `axl*` 函数（17.4 文档索引 861 个）、事务、报表 | `axlDBGetDesign`、`axlDBCreateLine`、`axlDRCUpdate` |
| 制造导出 | Gerber/钻孔/IPC/PDF | `artwork`、`nctape`、`ipc2581_out`、`pdf_out` |

### 5.3 编辑器命令规模 `[实测]`

- `doc/algcmdref/algcmdref.tgf`：**2102** 条命令。
- 布线相关 40+：`assign_route_layer`、`create_fanout`、`fanout_by_pick`、`slide`、`gloss`、`delay_tune`、`bundle_*`、`rplan_bundled_*`、`swap_pins` 等。
- 约束属性：`MIN_LINE_WIDTH`、`MAX_VIA_COUNT`、`DIFFP_PRIMARY_GAP`、`MAX_XTALK`、`STUB_LENGTH`、`TOTAL_ETCH_LENGTH_MIN`、`MAX_LINE_EXIT_ANGLE`、`PIN_DELAY` 等。

---

## 6. Allegro PCB Router（SPECCTRA）

### 6.1 阶段

`doc/specctra/specctra.tgf` 的 Autoroute 菜单 `[实测]`：

```text
Setup → Pre_Route_Fanout → Pre_Route_Seed_Vias → Pre_Route_Wirebonds
      → Pre_Route_Bus_Routing → Route → Clean → Post_Route_Critic
      → Post_Route_Shield → Post_Route_Filter_Routing
      → Post_Route_Center_Wires → Post_Route_Spread_Wires
      → Post_Route_Testpoints → Post_Route_Miter_Corners
```

### 6.2 批处理

`share/specctra/tutorial/alternat.do` `[实测]`：

```text
bestsave on $\altbest.wir
status_file $\altroute.sts
unit mil
rule pcb (clearance 7 (type wire_wire))
rule pcb (width 7)
grid smart (via 1)(wire 1)
bus diagonal
fanout 5
route 25
clean 2
route 50 16
clean 4
write routes $\altfinal.rte
report status $\altfinal.sts
```

### 6.3 内部组件 `[实测]`

`apr.exe` 符号：`CCommand`（pass 调度）、`CGuide/CDynamicGuide`（全局 guide + 冲突账本）、`CRouteAssigner`（层/网络分配）、`CTriangleRouter`（三角剖分 + A*）、`CPusher`（推挤）、`CViaMaker`（BGA/Die 过孔）、`CBundleRouter`（成组/差分）。

---

## 7. 封装与 SiP

### 7.1 APD / SiP Layout `[文档]`

| 项 | 内容 |
|---|---|
| 定位 | 封装基板、SiP、MCM 设计 |
| 入口 | `apd.exe`；产品选择 4 档 |
| 核心模块 | Die/芯片堆叠、Wirebond、Flip-chip、Cavity、Substrate 叠层、BGA 球阵列 |
| 关键能力 | 芯片-封装协同、RDL/凸点、引线键合、腔体、3D 堆叠、RF 布局 |
| 输出 | `.mcm/.sip`、基板制造数据 |

### 7.2 与 PCB 的关系

APD/SiP 与 Allegro 共用 SKILL 与约束引擎，但对象模型是封装（die/ball/bond finger），不是板级器件。

---

## 8. Sigrity 信号/电源完整性

### 8.1 产品分工 `[文档]`

| 产品 | 定位 | 典型输入 | 典型输出 |
|---|---|---|---|
| Sigrity Aurora | 板级 SI/PI 一体化 | `.brd`、`.dml`、IBIS | S 参数、眼图、PDN 阻抗 |
| SystemSI | 系统级串行/并行链路 | 拓扑、IBIS-AMI、S 参数 | 眼图、Bathtub、通道报告 |
| SystemPI | 系统级电源完整性 | 叠层、PDN、电流分布 | 阻抗曲线、直流压降、热 |
| SystemTI | 热分析（Thermal Integrity） | 功耗、封装/板结构 | 温度分布、热阻 |
| Topology Workbench | 拓扑编辑与前仿真 | 网络拓扑、模型 | 拓扑方案、预布局评估 |

### 8.2 工作流

```text
设计/叠层 → 模型提取（DML/S 参数/IBIS） → 拓扑/网络 → 仿真 → 优化 → 报告
```

`brd2dml.exe` 把板级模型导出为 `.dml`，是 Allegro → Sigrity 的常用桥。

---

## 9. 库、数据维护与制造工具链

### 9.1 库与维护

| 工具 | 作用 | 入口 |
|---|---|---|
| Library Creator | 建库/符号/焊盘 | `tools\lcclient\bin\libcreator.exe` |
| Padstack Editor | 焊盘栈编辑 | Allegro 内 `padstack` / `Padstack Designer` |
| DB Doctor | 数据库体检/修复/升级 | `dbdoctor.exe`、`dbdoctor_ui.exe` |
| Up-rev | 旧格式升级 | `allegro_uprev.exe` |
| Viewer | 只读查看 | `allegro_free_viewer.exe` |

### 9.2 制造与交换 CLI `[实测]`

| 工具 | 作用 | 关键参数 |
|---|---|---|
| `artwork.exe` | Gerber | 需要 `art_param.txt` |
| `nctape.exe` | Excellon 钻孔 | 输出 `*.drl` |
| `ipc2581_out.exe` | IPC-2581 | `-l -b -d -n -p -k -O -I -S -o` |
| `ipc356_out.exe` | IPC-356 网表测试 | `<brd> <out>` |
| `pdf_out.exe` | PDF 装配图 | `-o -r` |
| `idx_out.exe` | IDX 机械交换 | `-o` |
| `extracta.exe` | 逻辑视图 XML | `-X` |
| `brd2dml.exe` | Sigrity DML | `<brd>` |
| `techfile.exe` | 工艺/约束导出 | `-w <brd> <tcfx>` |
| `dbstat.exe` | 版本/元信息 | `-v -e` |
| `report.exe` | 30+ 种报表 | `-v <code>` |

`report.exe` 的报表码包括 `bom`、`drc`、`net`、`sum`、`x-section`、`eln`、`ucn`、`vialist_net`、`film` 等 `[文档]`。

---

## 10. 能力矩阵

| 能力 | Capture | PSpice | PCB Editor | Presto | Router | APD/SiP | Aurora/SystemSI/PI | 制造 CLI |
|---|---|---|---|---|---|---|---|---|
| 原理图 | ● | ○ | ○ | ● | – | – | – | – |
| 布局 | – | – | ● | ● | – | ● | – | – |
| 交互布线 | – | – | ● | ● | ● | ● | – | – |
| 自动布线 | – | – | ○ | ○ | ● | ○ | – | – |
| 约束管理 | ○ | – | ● | ● | ● | ● | – | – |
| 铜皮/等长 | – | – | ● | ● | ○ | ● | – | – |
| SI/PI | – | ○ | ○ | – | – | – | ● | – |
| 封装/基板 | – | – | – | – | – | ● | – | – |
| 制造输出 | – | – | ● | ● | – | ● | – | ● |
| 脚本/批处理 | ○ | ○ | ● | ○ | ● | ● | ○ | ● |

● 主力能力；○ 部分/通过接口；– 不涉及。

---

## 11. 自动化体系

| 层 | 入口 | 说明 |
|---|---|---|
| SKILL | `axl*` 861 个函数 | 读写数据库、约束、DRC、制造导出 |
| 命令 | `algcmdref` 2102 条 | 菜单/命令行的完整算子集 |
| 批处理 | `-s <script>`、`.scr`、`.do` | GUI 回放与 Router 脚本 |
| CLI | `tools\bin\*.exe` | 制造/转换/报表，多数免签出 |
| 外部桥 | `ipcBeginProcess` + TCP | 常驻 GUI 的外部控制 |

已知限制 `[实测]`：`allegro -nograph -s` 在本机报 `No licenses available`，编辑器类自动化必须走 GUI；Router 可用 `specctra.exe -do ... -quit` 无界面批处理。

---

## 12. 按任务选型

| 任务 | 推荐组合 |
|---|---|
| 中小板快速设计 | OrCAD X Professional Plus + Allegro X Designer Plus |
| 复杂板/高速 | Allegro X Designer Plus + Router 256U + Sigrity Aurora |
| 封装/SiP | APD Expert + SiP Layout + Integrity 3D-IC |
| 系统链路 | SystemSI Suite + Topology Workbench + Advanced SI II |
| 电源完整性 | SystemPI + Advanced PI II + Celsius Advanced PTI |
| 制造交付 | PCB Editor + artwork/nctape/ipc2581_out |
| 批量/自动化 | GUI + SKILL 桥；Router 用 `.do`；制造用 CLI |

---

## 附录 A：授权选择项汇总

| 产品 | 档位数 | 最高档 |
|---|---|---|
| Allegro PCB Editor | 5 | Allegro Enterprise PCB Designer |
| OrCAD X / Presto | 3 | OrCAD X Professional Plus |
| APD | 4 | Allegro X APD Expert |
| Router | 24 | Allegro PCB Router 256U L（按容量） |
| Aurora | 2 | Sigrity Aurora PCB Analysis |
| SystemSI/TopWb | 12 | Sigrity Enterprise / SystemSI Suite |
| SystemPI | 4 | Advanced PI II |
| Capture | 随 license | Capture CIS（最高档） |
| PSpice | 随 license | PSpice AD + AA |

## 附录 B：证据

| 结论 | 来源 |
|---|---|
| 产品与入口 | `cadence/INVENTORY.md`、`tools\bin` 目录 |
| 授权选项 | 各产品启动器弹窗（实测） |
| APD 产品码 | `share\pcb\batchhelp\apd.txt` |
| 编辑器命令规模 | `doc\algcmdref\algcmdref.tgf` |
| Router 阶段 | `doc\specctra\specctra.tgf`、`share\specctra\tutorial\alternat.do` |
| Router 内部组件 | `tools\bin\apr.exe` 符号 |
| 制造 CLI | `share\pcb\batchhelp\*.txt` |
| 现有自动化 | `cadence/batch/`、`cadence/gui/` |
