# APD / SiP Layout

> 适用范围：Cadence OrCAD X / Allegro X 25.1（SPB_25.1）。本文的“实测”只代表本机在记录日期可达的状态；许可服务停止时，已有成功记录与当前 blocked 状态分开标注。

## 产品定位

APD 面向封装与基板：Die、Cavity、Wirebond、Flip-chip/Bump、Substrate、BGA 和 3D 堆叠。它复用 Allegro 的对象与 SKILL 基础，但设计对象和制造输出语义面向封装。

| 项 | 内容 |
|---|---|
| 产品组 | APD / SiP Layout |
| 主要入口 | `apd.exe（引擎实际由 allegro.exe 提供）` |
| 安装根 | `D:\software\Cadence\SPB_25.1` |
| 典型证据 | [APD 产品框](../../evidence/screenshots/apd/01_apd_product_choices.png)、[封装视图](../../evidence/screenshots/apd/03_apd_layout_fulladd.png)。 |

## 启动与许可门禁

本机 APD 启动框实测 4 档：Advanced Package Designer、APD Layout、APD Professional、APD Expert。历史实测用 APD Layout 打开 `fulladd_placed_swp.mcm`，读到 4 器件、18 网络、0 DRC。当前复核在无许可服务时选择产品后报 `No product licenses found`。

启动器弹出的产品列表是**当前 license 文件允许签出的档位**，不是软件全部功能清单。自动化不要用“可执行文件存在”推断可运行；应先枚举产品框，再记录实际选择项和错误。

## 数据模型

`.mcm/.sip` 是设计数据库；Die、Bond Finger、Bond Wire、Bump、Ball、Cavity、Substrate 层和封装规则构成对象模型。工程通常依赖同目录的器件、ECO 和符号文件。

## 功能模块

| 功能 | 作用 | 输入 | 输出 | 注意事项 | 实测状态 |
|---|---|---|---|---|---|
| APD 产品选择 | 选择 APD/SiP 产品档位 | 许可产品列表 | APD 会话 | 4 档；不同档位影响 Die/Wirebond/RF 等功能 | verified |
| 封装工程打开 | 打开 .mcm/.sip 及同目录工程上下文 | 完整工程目录，不只是数据库文件 | 封装布局画布与器件表 | 只拷 .mcm 可能打开空画布 | verified |
| Die 与堆叠 | 放置裸片、叠层、腔体和互连 | Die 定义、叠层/间隙规则 | Die stack、3D 关系 | 需要明确 die 朝向、坐标系和 bond pad | partial |
| Wirebond | 建立 die 到基板/引脚的引线键合 | bond finger、pad、线弧参数 | Wirebond 几何与网络 | 线弧/间距/跨线是主要 DRC 来源 | partial |
| Flip-chip/Bump | 建立凸点、RDL 和倒装互连 | bump map、die pad、基板 pad | Bump/RDL 连接 | bump 阵列与 escape 必须协同 | partial |
| Substrate/BGA | 定义基板叠层、球阵列和逃线 | 叠层、球图、过孔规则 | BGA balls、基板走线 | 球径/间距与制造能力需匹配 | partial |
| 封装 DRC/DFM | 检查键合、腔体、间距和基板制造规则 | 封装几何、规则 | DRC/DFM 报告 | 封装规则与板级规则不同 | verified |
| 封装制造交换 | 导出基板/装配/封装数据 | 封装设计、层/格式配置 | Gerber/IPC/STEP 等 | 先确认输出层与 die/bond 表达 | partial |
| SKILL 对象读取 | 读取器件/网络/DRC，做批量检查 | 已打开的封装、SKILL 探针 | 文本/JSON 统计 | 与 PCB Editor 共用 SKILL 对象模型但对象类型不同 | verified |

## 主要输入与输出

输入：`.mcm/.sip` 与同目录工程、Die/BGA 定义、基板叠层、键合/凸点规则。输出：封装数据库、DRC/DFM、Gerber/IPC/STEP 等基板交付物。

## 注意事项

只复制 `.mcm` 可能打开空画布；必须带工程目录。封装 DRC 与板级 DRC 不是同一套规则。

## 自动化入口

- GUI：以原生窗口标题和控件树定位；Qt 与 MFC 对话框的控件树质量不同，AX 不可用时用截图+坐标兜底。
- CLI：优先使用工具自己的批处理帮助和退出码，不以 stdout 为空判断成功。
- SKILL：适用于 PCB Editor/APD 等共享 Allegro 引擎的会话；返回值类型要用 `%L` 输出。

## 相关页面

- [总览与架构](../00_overview/README.md)
- [文件格式](../00_overview/file-formats.md)
- [自动化总览](../10_automation/README.md)
