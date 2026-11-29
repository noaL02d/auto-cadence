# Allegro X PCB Editor

> 适用范围：Cadence OrCAD X / Allegro X 25.1（SPB_25.1）。本文的“实测”只代表本机在记录日期可达的状态；许可服务停止时，已有成功记录与当前 blocked 状态分开标注。

## 产品定位

Allegro X PCB Editor 是板级实现中心：消费原理图/网表，维护器件、网络、叠层、约束、走线、铜皮、DRC 和制造输出。它也是本机自动化证据最完整的产品。

| 项 | 内容 |
|---|---|
| 产品组 | Allegro X PCB Editor |
| 主要入口 | `allegro.exe` |
| 安装根 | `D:\software\Cadence\SPB_25.1` |
| 典型证据 | [产品选择](../../evidence/screenshots/pcb-editor/07_pcb_product_choices.png)、[板级界面](../../evidence/screenshots/pcb-editor/06_pcb_editor_board.png)、[SKILL 桥接](../../evidence/screenshots/pcb-editor/08_bridge_listening.png)。 |

## 启动与许可门禁

启动会弹 `Cadence 25.1 ALLEGRO Product Choices`，实测 5 项：Allegro Enterprise PCB Designer、Allegro X Designer Plus、Allegro X Artist、Allegro X Designer、Allegro X Venture。当前复核选择 Enterprise 后能进入 Start Page，但打开设计的许可依赖 license 服务；`5280@localhost` 当前无监听时，Aurora/APD 会报 `No product licenses found`。

启动器弹出的产品列表是**当前 license 文件允许签出的档位**，不是软件全部功能清单。自动化不要用“可执行文件存在”推断可运行；应先枚举产品框，再记录实际选择项和错误。

## 数据模型

设计数据库是 `.brd`。对象包括 Design、Component、Pin、Net、Cline、Via、Shape、Constraint、DRC、Text、Layer/Subclass。SKILL 的 `axl*` 函数可直接读写这些对象。

## 功能模块

| 功能 | 作用 | 输入 | 输出 | 注意事项 | 实测状态 |
|---|---|---|---|---|---|
| 产品选择与版本 | 选择 PCB 产品档位并打开数据库 | 许可产品列表、.brd | PCB Editor 会话 | -nograph 批处理在本机曾因许可失败；GUI 会话可用 | verified |
| 设计对象查询 | 读取器件、网络、引脚、DRC、层与属性 | 已打开的 .brd | 对象清单、属性、计数 | SKILL 返回值可能是 list，格式化用 %L 而非 %s | verified |
| 板框与叠层 | 定义板框、层叠、材料和厚度 | 板框几何、叠层参数 | 设计叠层与截面 | 制造输出和阻抗计算依赖正确叠层 | indexed |
| 手动/自动放置 | 摆放器件并检查密度/连接关系 | 器件清单、板框、布局规则 | 器件位置与布局报告 | 自动布局需要约束和可布性评估 | partial |
| 引脚交换/门交换 | 优化引脚或门分配以改善布线 | 器件引脚/门定义、交换规则 | 更新后的连接关系 | 会改变网表映射，必须回写原理图或记录 ECO | partial |
| Constraint Manager 规则 | 定义间距、线宽、过孔、差分、等长和区域规则 | 网络/器件/区域、规则值 | 约束数据库与 DRC 依据 | 规则优先级和区域覆盖容易冲突 | partial |
| 交互式布线 | 手工或半自动连接网络 | 网络、引脚、层、线宽/过孔规则 | Cline、Via、连接关系 | 推挤/滑动会改变邻近走线；注意锁定对象 | partial |
| 扇出 | 为 BGA/高密度器件生成 escape 过孔和短线 | 器件、过孔规则、扇出方向 | Fanout 走线与过孔 | 扇出失败会造成后续自动布线不可达 | partial |
| 自动布线接口 | 把设计交给 Allegro PCB Router/外部 router | 导出 DSN、规则、层映射 | RTE/SES 或回灌结果 | 需要先完成器件放置和规则；回灌前备份 | verified |
| 动态/静态铜与挖空 | 建立电源地铜皮、禁布区、孤岛和避让 | 铜皮边界、网络、优先级、避让规则 | Shape 对象与更新后的铜皮 | 动态铜更新可能改变几何；保存前检查孤岛 | indexed |
| 差分对与等长 | 定义差分对、相位/长度匹配与蛇形 | 差分对规则、目标长度、拓扑 | 差分走线、Delay Tune 对象 | 参考层和回流路径与线长同样重要 | partial |
| 阻抗/回流路径检查 | 查看叠层阻抗、参考平面和跨分割 | 叠层、网络、平面 | 阻抗/回流检查报告 | 跨分割和参考层切换是常见隐患 | partial |
| 在线 DRC/批量 DRC | 检查间距、物理、电气和制造规则 | 规则数据库、设计几何 | DRC 标记/报告 | DRC 过期不等于无错误；输出前重新更新 | verified |
| 测试点与 DFM | 添加测试点并检查可制造性 | 网络、测试点规则、DFM 规则 | 测试点、DFM 报告 | 测试点会占用布线空间；需与夹具确认 | partial |
| Gerber/钻孔/IPC/PDF | 把设计转换为制造与装配交付物 | .brd、art_param、film/层配置 | .art/.drl/.xml/.pdf | 输出前确认叠层、钻孔表、板框和 DRC | verified |
| SKILL 持久会话桥 | 通过外部 TCP helper 在常驻 GUI 中查询/修改设计 | SKILL 表达式、helper 地址、设计副本 | JSON/文本响应、修改后的设计 | 路径含空格会拆断 ipcBeginProcess；helper 放无空格目录 | verified |

## 主要输入与输出

输入：`.brd`、网表/ECO、封装库、焊盘栈、约束和叠层。输出：更新后的 `.brd`、DRC/报告、Gerber、Excellon、IPC-2581、IPC-356、PDF、IDX、STEP、DML、XML 等。

## 注意事项

传统 `allegro -nograph -b` 路线在本机曾因许可失败；已跑通的路线是 GUI 会话 + SKILL/桥接，以及不签出许可的转换 CLI。不要用同一个 `.brd` 并发写；所有写测试使用副本。

## 自动化入口

- GUI：以原生窗口标题和控件树定位；Qt 与 MFC 对话框的控件树质量不同，AX 不可用时用截图+坐标兜底。
- CLI：优先使用工具自己的批处理帮助和退出码，不以 stdout 为空判断成功。
- SKILL：适用于 PCB Editor/APD 等共享 Allegro 引擎的会话；返回值类型要用 `%L` 输出。

## 相关页面

- [总览与架构](../00_overview/README.md)
- [文件格式](../00_overview/file-formats.md)
- [自动化总览](../10_automation/README.md)
