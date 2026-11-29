# Sigrity Aurora / SystemSI / SystemPI / SystemTI / Topology Workbench

> 适用范围：Cadence OrCAD X / Allegro X 25.1（SPB_25.1）。本文的“实测”只代表本机在记录日期可达的状态；许可服务停止时，已有成功记录与当前 blocked 状态分开标注。

## 产品定位

Sigrity 产品线负责 SI、PI、热和互连模型。Aurora 与 PCB Editor 共享板级数据入口，SystemSI/PI/TI 面向系统级拓扑、PDN 和热分析，Topology Workbench 用于拓扑编辑和预仿真。

| 项 | 内容 |
|---|---|
| 产品组 | Sigrity Aurora / SystemSI / SystemPI / SystemTI / Topology Workbench |
| 主要入口 | `aurora.exe / SystemSI.exe / SystemPI.exe / SystemTI.exe / TopWb.exe` |
| 安装根 | `D:\software\Cadence\SPB_25.1` |
| 典型证据 | [Aurora 产品框](../../evidence/screenshots/aurora/04_aurora_products.png)、[历史工作流界面](../../evidence/screenshots/aurora/05_aurora_main.png)。 |

## 启动与许可门禁

Aurora 启动框实测 2 项：Sigrity Aurora PCB Analysis、Token (2)。SystemSI/TopWb 启动框实测 12 项；SystemPI 4 项；SystemTI 2 项（Celsius Studio Advanced/Advanced V8）。当前复核 Aurora 选择产品后报无许可，历史 Aurora 主界面曾枚举 13 个工作流但未完成求解。

启动器弹出的产品列表是**当前 license 文件允许签出的档位**，不是软件全部功能清单。自动化不要用“可执行文件存在”推断可运行；应先枚举产品框，再记录实际选择项和错误。

## 数据模型

输入通常从 `.brd`、`.dml`、S 参数、IBIS/IBIS-AMI、叠层材料和负载/边界条件组成；分析对象是网络、端口、拓扑、PDN、功耗场景和模型。输出是 S 参数、阻抗、眼图、IR Drop、热图和报告。

## 功能模块

| 功能 | 作用 | 输入 | 输出 | 注意事项 | 实测状态 |
|---|---|---|---|---|---|
| Aurora 产品选择 | 选择 Aurora PCB Analysis 或 token | 许可产品列表 | Aurora 会话 | Token 是并发授权语义，不等于功能档位 | verified |
| Design Setup | 材料、叠层、DC 网络、器件、XNet、差分对准备 | .brd/.dml、叠层/材料 | 可分析设计数据 | 材料/叠层缺失会让阻抗和 IR Drop 失真 | partial |
| Impedance | 检查传输线/过孔阻抗与不连续 | 叠层、材料、网络、参考平面 | 阻抗曲线/报告 | 需要正确激励和参考平面 | partial |
| Coupling/Crosstalk | 评估相邻网络耦合与串扰 | 网络、层、间距、激励 | 耦合/串扰报告 | 端口与激励定义决定可比性 | partial |
| Reflection/Return Path | 检查反射和回流路径 | 网络、参考平面、端口 | S 参数/眼图/回流报告 | 跨分割与参考层切换是关键 | partial |
| IR Drop / DC Resistance | 计算直流压降和电源网络电阻 | DC 网络、电流源、铜皮/过孔 | IR Drop/电阻报告 | 电流负载与铜厚设置必须合理 | partial |
| Power Inductance | 评估电源分配网络的局部电感 | PDN 几何、端口 | 电感/阻抗结果 | 端口参考与网格精度影响结果 | partial |
| Thermal | 板级热分析入口 | 功耗、材料、边界条件 | 温度分布 | 需要热参数和边界条件；不是纯几何检查 | partial |
| Topology/Interconnect Model Extraction | 抽取拓扑与互连模型 | 设计网络、叠层、材料 | 拓扑、S 参数/DML | 模型端口和参考平面必须记录 | partial |
| SystemSI 产品选择 | 选择串行/并行链路或套件授权 | 许可产品列表 | SystemSI 会话 | 需模型/拓扑；直接打开板级设计未必够 | partial |
| 串行/并行链路仿真 | 搭建 TX-通道-RX 拓扑并求眼图/浴盆 | IBIS-AMI/IBIS、S 参数、拓扑 | 眼图、浴盆、通道报告 | 模型版本/开关条件必须记录 | partial |
| PDN 阻抗/直流分析 | 系统级电源完整性与 PDN 评估 | 叠层、PDN、负载、模型 | 阻抗/压降/报告 | 负载和去耦模型决定结果 | partial |
| 系统热完整性 | 评估封装/板/系统的温度分布 | 功耗、材料、边界条件 | 热图/温度报告 | 边界条件和功耗场景必须明确 | partial |
| Topology Workbench | 编辑拓扑、分配模型和预仿真 | 网络拓扑、模型库 | 拓扑方案与预仿真结果 | 拓扑与 PCB 实现要保持同步 | partial |

## 主要输入与输出

输入：板级/封装数据、材料、叠层、DC 网络、模型、激励、端口和边界条件。输出：S 参数、阻抗、眼图、IR Drop、热结果和模型文件。

## 注意事项

启动成功不等于可求解；Design Setup 缺失、模型缺失或求解器无许可都会让工作流停在中间态。必须保存 setup 和求解日志，不能只截图首页。

## 自动化入口

- GUI：以原生窗口标题和控件树定位；Qt 与 MFC 对话框的控件树质量不同，AX 不可用时用截图+坐标兜底。
- CLI：优先使用工具自己的批处理帮助和退出码，不以 stdout 为空判断成功。
- SKILL：适用于 PCB Editor/APD 等共享 Allegro 引擎的会话；返回值类型要用 `%L` 输出。

## 相关页面

- [总览与架构](../00_overview/README.md)
- [文件格式](../00_overview/file-formats.md)
- [自动化总览](../10_automation/README.md)
