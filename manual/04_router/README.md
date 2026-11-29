# Allegro PCB Router / SPECCTRA

> 适用范围：Cadence OrCAD X / Allegro X 25.1（SPB_25.1）。本文的“实测”只代表本机在记录日期可达的状态；许可服务停止时，已有成功记录与当前 blocked 状态分开标注。

## 产品定位

Router 负责把已放置的 PCB 设计转换成扇出、走线和清理结果。它使用 SPECCTRA 的 DSN/DO/RTE/SES/WIR 交换体系，与 PCB Editor 的 `.brd` 数据库分工明确。

| 项 | 内容 |
|---|---|
| 产品组 | Allegro PCB Router / SPECCTRA |
| 主要入口 | `tools/bin/32bit/specctra.exe；apr.exe 为引擎` |
| 安装根 | `D:\software\Cadence\SPB_25.1` |
| 典型证据 | [路由结果截图](../../evidence/screenshots/router/board1_after.png)；2026-11-26 的 256U 全链路结果见 [autopilot router-lesson1](../../autopilot/evidence/router-lesson1/README.md)。 |

## 启动与许可门禁

Router 启动器有 24 个产品档位。2026-11-26 通过 `specctra.exe design.dsn -do router.do -quit` 复测，UIA 实时枚举到 `Allegro PCB Router 256U L with ADV and DFM Option and HP Option`，选中后完成 setup → bus → fanout → route → clean，Cadence 在 `.did` 中记录了实际产品。当前可据此区分“列表可见”和“该档位实际跑通”。

启动器弹出的产品列表是**当前 license 文件允许签出的档位**，不是软件全部功能清单。自动化不要用“可执行文件存在”推断可运行；应先枚举产品框，再记录实际选择项和错误。

## 数据模型

Router 对象是设计、层、网络、连接、规则、guide、via 和 pass 统计。`.dsn` 是输入，`.do` 是批处理脚本，`.rte/.ses` 是回灌结果，`.sts/.wir` 是状态与检查点。

## 功能模块

| 功能 | 作用 | 输入 | 输出 | 注意事项 | 实测状态 |
|---|---|---|---|---|---|
| Router 产品选择 | 选择 Router 容量/选项档位 | 许可产品列表 | Router 会话 | 容量档位限制层数/引脚；自动化需固定选择项 | verified |
| DSN 导入 | 读取 SPECCTRA 设计与层映射 | .dsn、规则、器件/网络 | Router 内部设计 | OrCAD 的 .dsn 不是 SPECCTRA .dsn；必须由 PCB Editor 导出 | verified |
| Setup / Rule / Grid | 设置线宽、间距、单位和布线网格 | .do、clearance/width/grid | Router 内部规则 | 规则改变后会影响扇出、过孔和布线通道 | verified |
| Bus | 总线预布；随装教程提供 diagonal 模式 | 网络分组、总线方向 | 总线 guide/走线、Bus pass | 会改变后续 Route 的起点和冲突分布 | verified |
| Fanout | 为高密度器件生成扇出和过孔 | 器件、网络、via/grid 规则 | fanout 走线、via、状态 | Fanout 可能占用通道；先看未连接数 | verified |
| Route passes | 按 guide/assign/push 迭代减少冲突 | DSN、规则、pass 次数 | RTE/WIR、pass 报告 | pass 是协商式收敛，不是一次成功 | verified |
| Clean | 减少过孔、整理走线并修复可清理问题 | 已布线设计 | 清理后的 WIR/RTE | Clean 也可能产生 Fail；检查最终 STS | verified |
| Testpoints/Miter/Shield/Spread | 测试点、倒角、屏蔽和线距扩散 | 后处理规则 | 后处理走线与报告 | 后处理可能破坏已满足的规则；逐项回归 DRC | partial |
| RTE/SES 回灌 | 把布线结果交回 PCB Editor | Router 结果、层映射 | .rte/.ses、回灌后的 .brd | 回灌前保留基线；检查网络/层/过孔映射 | verified |
| do 脚本与状态文件 | 无界面回放扇出/布线/清理流程 | .do、DSN、产品选择 | .sts/.wir/.rte、stdout | 用 -quit；产品选择框需预处理；超时和失败要保留 | verified |
| 结构化批处理 | 编译阶段、执行、解析 pass 和产品 | RouterPlan、DSN | router-result.json、run.json、events.jsonl | 未知语法必须显式 raw，不能猜测 | verified |

## 主要输入与输出

输入：PCB Editor 导出的 SPECCTRA `.dsn`、层映射、规则和 `.do`。输出：`.rte/.ses`、pass 表、SS/STS 报告和回灌后的板级布线。

## 注意事项

DSN 扩展名与 Capture `.dsn` 冲突；不要把原理图数据库直接喂给 Router。自动布线完成后必须回灌并重新跑 DRC。

## 自动化入口

- GUI：以原生窗口标题和控件树定位；Qt 与 MFC 对话框的控件树质量不同，AX 不可用时用截图+坐标兜底。
- CLI：`cadence-auto router` 已把产品选择、阶段编译、执行、状态解析和错误事件接入共享 Core；完整命令见 [Router CLI](../../autopilot/docs/ROUTER_CLI.md)。
- SKILL：适用于 PCB Editor/APD 等共享 Allegro 引擎的会话；返回值类型要用 `%L` 输出。

## 相关页面

- [总览与架构](../00_overview/README.md)
- [文件格式](../00_overview/file-formats.md)
- [自动化总览](../10_automation/README.md)
