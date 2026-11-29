# 内置套餐

每个 workflow 目录保存流程、位置变量、插件绑定与错误策略：

- `profile.json`：流水线、默认参数和错误策略。
- `templates/`：截图模板（可选）。

Router 参数不再属于 workflow，而是单独保存在 `../routers/<id>/router.json`。Workflow 中的
`kind: "plugin"` 步骤使用 `plugin: "cadence.router"`、`config: <router-id>`，并绑定
`INPUT`/`OUTPUT` 端口。Plugin 端口契约位于 `../plugins/cadence.router/plugin.json`。

位置变量保存在 workflow 的 `locations` 中。`INPUT` 是只读系统变量，其他变量可以互相依赖，
但展开后必须是绝对路径。

当前可直接跑稳定的是 `pcb-manufacturing` 和 `router-autoroute`；其余套餐用于 GUI/窗口/UIA 录制和后续许可环境下的实机回归。

补充：

- `maa-window-smoke`：验证 MaaFramework Tasker/Resource/Win32 Controller。
- `ui-window-capture`：通过 C++ Agent 查找窗口、截图和 UIA dump。
