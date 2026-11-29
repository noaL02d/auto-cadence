# 自动化总览

## 目标

让后续 AI/脚本可以可靠地：

1. 发现本机产品和能力。
2. 选择正确的 GUI/CLI/SKILL 路线。
3. 在副本上执行任务。
4. 从结构化结果判断成功、部分成功还是 blocked。
5. 保留可复现证据。

## 四种路线

| 路线 | 适用 | 优点 | 主要风险 |
|---|---|---|---|
| GUI 自动化 | 启动器、交互命令、无 CLI 的工作流 | 覆盖广 | 控件树不稳定、弹窗异步 |
| CLI 子进程 | 制造、报告、转换 | 可并行、易记录 | 退出码与产物可能不一致 |
| SKILL | PCB Editor/APD 对象读写 | 结构化、可精细控制 | 常驻 GUI、类型/版本敏感 |
| TCP 桥 | 外部程序长期控制 SKILL 会话 | 不需要每次操作界面 | 端口/路径/超时/并发 |

## 推荐入口

- [GUI 自动化](gui-automation.md)
- [CLI 自动化](cli-automation.md)
- [SKILL 与 TCP 桥](skill-bridge.md)
- [安全、并发与证据](safety-concurrency.md)
- [调用配方](cookbook.md)
- [Cadence Autopilot 共享执行平台](autopilot.md)

## 当前环境

本机 2026-11-24 的 `5280@localhost` 未监听；产品框可枚举但实际会话可能 blocked。自动化必须先探测许可，再决定是否启动重型 GUI 任务。
