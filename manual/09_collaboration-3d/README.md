# 协作、3D 与迁移

## EDM / Pulse

安装清单包含 `Allegro X EDM and Pulse`。相关可执行文件包括 `EDMFlowManagerJRE.exe`、`pulsepreview.exe`、`pulsevcs64.dll` 等。它依赖工程库、账号、数据库和团队服务，不能仅凭启动器存在推断可用。

本机复核：直接启动 Flow Manager 没有形成可交互窗口；当前将其标为 `blocked/needs-service`，需要先确认 EDM/Pulse 服务端、工程库连接和账号配置。

## PCB 3D

PCB Editor 内有 `3D Canvas` / `3DX Canvas` 入口，独立工具包括 `pcb3d.exe` 和 `tools/3dviewer/3DVU.exe`。3D 输出的关键输入是板框、器件高度、3D 模型和坐标系；输出是 3D 视图、STEP/3D 交换或干涉检查结果。

本机复核：`pcb3d.exe` 直接启动没有保持窗口，`3DVU.exe` 出现系统错误对话框。结论是“需要带设计/模型的调用上下文”，不能把裸启动失败当成 3D 能力缺失。

## Design Migration

`DesignMigration.exe` 面向其他 PCB 数据迁移到 Allegro。迁移不是单纯格式转换：库、层、网络、约束和封装映射都要重建。输入源设计和转换配置，输出 Allegro 设计与迁移报告；必须在副本上执行并逐项核对。

## 证据边界

这三个方向的共同问题是“启动上下文”比“功能菜单”更重要。文档中把启动、服务连接、设计打开和实际任务分开记录，避免把工具存在误写成流程可用。
