# OrCAD Capture / Capture CIS

> 适用范围：Cadence OrCAD X / Allegro X 25.1（SPB_25.1）。本文的“实测”只代表本机在记录日期可达的状态；许可服务停止时，已有成功记录与当前 blocked 状态分开标注。

## 产品定位

Capture 是 SPB 原理图前端：把器件、连接、层次和属性组织成可检查、可导出、可与 PCB 交叉定位的设计数据库。Capture CIS 在同一编辑器上增加器件信息、供应链字段和 BOM 数据。

| 项 | 内容 |
|---|---|
| 产品组 | Capture / Capture CIS |
| 主要入口 | `Capture.exe` |
| 安装根 | `D:\software\Cadence\SPB_25.1` |
| 典型证据 | [产品选择截图](../../evidence/screenshots/pcb-editor/07_pcb_product_choices.png)；Capture 对话框控件树见 [GUI 冒烟证据](../../evidence/gui-smoke.md)。 |

## 启动与许可门禁

本机启动会弹 `25.1 Capture CIS Product Choices`，实测列出 13 个套件项，包括 `OrCAD X Capture`、`OrCAD X Capture and CIS` 等。选择套件后才会进入工作区；本次复核时 Capture 主窗口一度无响应，作为当前环境 UI 风险记录，不把该次尝试算作打开成功。

启动器弹出的产品列表是**当前 license 文件允许签出的档位**，不是软件全部功能清单。自动化不要用“可执行文件存在”推断可运行；应先枚举产品框，再记录实际选择项和错误。

## 数据模型

工程以 `.opj` 组织，设计数据库为 `.dsn`；页内器件、网络、总线、端口、层次块是核心对象。网表、BOM 和交叉探测是它与 PCB/PSpice 的接口。

## 功能模块

| 功能 | 作用 | 输入 | 输出 | 注意事项 | 实测状态 |
|---|---|---|---|---|---|
| 产品档位选择 | 选择当前可签出的 Capture/CIS/OrCAD 套件 | 许可证服务、产品列表 | Capture 会话与可用命令集 | 列表随许可变化；自动化应先枚举并选择固定项 | verified |
| 新建/打开工程 | 以 .opj 组织原理图、库与输出 | .opj/.dsn、库路径 | 工程会话、设计缓存 | .opj 与 .dsn 不可混淆；移动工程要带全部依赖 | indexed |
| 器件放置 | 从库中放置符号并建立参考位号 | 库符号、器件参数 | 原理图器件实例 | 库路径/封装映射缺失会导致后续网表失败 | indexed |
| 导线/总线/网络标签 | 建立电气连接并命名网络 | 引脚、网络名、页内/跨页连接 | 连接关系与网络名 | 网络名是 PCB 约束和网表的关键；避免自动名漂移 | indexed |
| 层次块与端口 | 用层次化方式复用子电路 | 层次块、端口、子页 | 层次网表与可复用模块 | 端口方向与层次引脚必须一致 | indexed |
| CIS 器件搜索与属性 | 从元件信息系统选取器件与供应链属性 | CIS 数据库、ODBC、物料字段 | 器件实例与 BOM 字段 | CIS 连接失败时仍可用本地库，但供应商字段缺失 | indexed |
| 电气规则检查（ERC） | 发现悬空、驱动冲突、单端网络等问题 | 原理图连接与器件规则 | ERC 报告与标记 | 先解决库/端口问题再导出网表 | indexed |
| 网表生成 | 生成 Allegro/PSpice/其他工具所需的连接网表 | 原理图、封装映射、网表格式 | 网表目录（pstxnet.dat 等） | 封装名、器件属性与版本必须匹配目标工具 | partial |
| BOM 导出 | 按属性生成物料清单与变体 | 器件属性、BOM 模板、变体设置 | BOM CSV/XLSX/报告 | 字段和分组由模板决定；先确认 DNP/替代料 | indexed |
| 与 Allegro 交叉探测 | 在原理图与 PCB 之间定位器件/网络 | 已链接的 Capture 工程与 PCB | 选中对象、交叉高亮 | 需要一致的 design name 和 netlist 状态 | indexed |
| PDF/打印 | 生成可审阅原理图 PDF 或打印件 | 原理图页、打印设置 | PDF/打印文件 | 检查页边框、网络标签和隐藏属性 | indexed |
| Tcl/命令与工程数据访问 | 批量做工程检查、属性修改或网表导出 | Capture 自动化脚本、工程对象 | 日志、修改后的工程/导出文件 | GUI 仍可能需要产品选择；先备份工程 | partial |

## 主要输入与输出

输入：`.opj/.dsn`、符号库、CIS 数据库、封装映射和 BOM 模板。输出：`.dsn`、Allegro/PSpice 网表、BOM、PDF/打印件、检查报告。

## 注意事项

`.dsn` 有两种完全不同的格式：Capture 原理图数据库与 SPECCTRA 布线交换文件同名。跨工具传递前必须核对来源和扩展名上下文。

## 自动化入口

- GUI：以原生窗口标题和控件树定位；Qt 与 MFC 对话框的控件树质量不同，AX 不可用时用截图+坐标兜底。
- CLI：优先使用工具自己的批处理帮助和退出码，不以 stdout 为空判断成功。
- SKILL：适用于 PCB Editor/APD 等共享 Allegro 引擎的会话；返回值类型要用 `%L` 输出。

## 相关页面

- [总览与架构](../00_overview/README.md)
- [文件格式](../00_overview/file-formats.md)
- [自动化总览](../10_automation/README.md)
