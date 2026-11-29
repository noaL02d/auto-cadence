# 实现状态

## 已完成（C++20 v2）

| 模块 | 状态 |
|---|---|
| JSON 值/解析/序列化 | 完成（无第三方依赖，确定性键序） |
| Workflow AST + JSON 往返 | 完成 |
| DSL lexer/parser/formatter | 完成；支持 `[id]`、`disable`、`# note`、`if/foreach/try/wait/assert/fail/emit` |
| 表达式（Pratt + 白名单函数） | 完成 |
| Validator（作用域/类型/capability/driver/路径） | 完成 |
| Planner（driver 链、mock 过滤） | 完成 |
| Capability/App/Locator registry | 完成 |
| Driver 接口与 mock/cli/desktop/console/vision | mock、cli 完成；desktop 依赖 Windows agent；console/vision 为占位 |
| SessionManager + session.json | 完成 |
| RunRecorder（plan/events/ui-trace/session/run） | 完成 |
| Interpreter（控制流、错误、wait） | 完成 |
| Router AppRuntime（策略编译、specctra、结果解析） | 完成（真机待验证） |
| Workspace / WorkflowService / RunService / doctor | 完成 |
| CLI 命令树 | 完成；含 `file`、`init`、`completion`、动态 capability 命令 |
| Capability CLI 元数据 + 命令索引 | 完成（保留名/别名冲突检查、最长路径匹配） |
| 交互 shell + 行编辑器 | 完成；Linux 实测，Windows 分支未编译验证 |
| Tab 补全与 shell 补全脚本 | 完成（bash/zsh/fish/PowerShell） |
| 内置 workflow/capability/app/strategy/schema | 完成 |
| Windows `ac-agent` | 已移植并扩展（launch/click-menu/probe 等） |

## 构建与测试

```bash
cmake --preset linux-debug
cmake --build --preset linux-debug -j
ctest --preset linux-debug --output-on-failure
```

结果：6/6 CTest 通过；`ac_tests` 138 项断言通过；7 条内置 workflow 全部通过 `fmt --check`、`validate --mock --strict` 和 mock 运行。

## 已验证（本机 Linux + mock）

以下命令在仓库内实际执行通过：

```bash
ac doctor
ac workflow list
ac workflow cat pcb-review
ac workflow fmt --check pcb-review
ac workflow validate pcb-review
ac workflow plan router-autoroute --input testdata/lesson1.dsn --mock --explain-drivers

ac run start router-autoroute --input testdata/lesson1.dsn --mock
ac run start pcb-review --input testdata/board_a.brd --mock
ac run start pcb-manufacturing --input testdata/board_a.brd --input testdata/board_b.brd --mock
ac run start orcad-open-close --input testdata/board_a.brd --mock
ac run start allegro-open-close --input testdata/board_a.brd --mock
ac run start orcad-open-design --input testdata/board_a.brd --mock
ac run start ui-window-capture --mock

ac capability commands
ac capability lint
ac router autoroute testdata/lesson1.dsn --mock
ac allegro gerber testdata/board_a.brd --mock
ac allegro drc testdata/board_a.brd --mock
ac file inspect testdata/board_a.brd
ac file which testdata/board_a.brd
ac file hash testdata/board_a.brd
ac init /tmp/ac_workspace --template minimal
ac completion bash

ac shell
# ac> open pcb-review
# pcb-review> run --input testdata/board_a.brd --mock
# pcb-review> back
```

验证点：每条 run 产出 `plan.json`、`events.jsonl`、`ui-trace.jsonl`、`session.json`、`run.json`；`assert` 基于输出对象工作；多输入 foreach 正常。

## 未验证/受限

- **真实 Cadence GUI**：`desktop` 驱动的 launch/capture/close/menu/uia 依赖 Windows 与 `ac-agent.exe`；当前沙箱为 Linux，未做真机回归。
- **console/vision driver**：保留接口，显式标记为 degraded/unavailable；planner 会回退。
- **Router 真机**：策略编译与 `.sts/.did` 解析已实现，但需要 Cadence 许可和 `specctra.exe` 才能实机验证。
- **Cadence 二进制格式**：`.brd`/`.dsn` 只作为输入文件传递，不在内核中解析。
- **分离式 run / cancel**：当前 run 同步执行；`cancel` 写入标记，供未来 detach 模式在节点边界检查。
- **MCP server**：尚未实现；Application API 已按可复用方式分层。
- **Windows 交互式终端**：行编辑器的 Windows 分支（`ReadConsoleInputW`）已实现但未在 Windows 编译/运行验证；Linux 分支已实测。
- **有状态直接调用**：`open/close/snapshot` 仍只作为 workflow 步骤；`--session` / `session serve` 待研究。
- **Windows 矩阵**：DPI、中英文、权限、RDP、多屏等仍需按 `docs/EXTENDING.md` 清单执行。

## 下一步建议

1. 在装有 Cadence 25.1 的 Windows 上设置 `CADENCE_ROOT`，构建 `ac-agent`，跑三条 golden run：
   - `orcad-open-close`
   - `allegro-open-close`
   - `router-autoroute`（真实 `.dsn`）
2. 用真机结果修正 `apps/*/locators` 与 `apps/*/app.json` 的窗口签名/产品对话框。
3. 接入 `console` driver（Allegro SKILL / OrCAD Tcl），把 DRC/导出优先走命令通道。
4. 实现 MCP server：`workflow.*`、`run.*`、`capability.*`、`artifact.*`、`session.*`，复用 `ApplicationFacade`。
5. 增加 capability 健康度：从 `ui-trace.jsonl` 统计成功率/回退率，写入 `doctor`。
