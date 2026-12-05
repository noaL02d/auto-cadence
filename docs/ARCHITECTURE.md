# 架构

> 目标：把“做什么”（workflow）、“怎么做”（capability）和“在这台机器上怎么落地”（app/locator/driver）彻底分开。GUI 只是 driver 的一种传输方式，不是产品形态。

## 1. 分层

```text
Surfaces        CLI · interactive shell · script runner · MCP（未来）
                     │ 同一 Application API
Application     Workspace · WorkflowService · RunService
                     │
Engine          Interpreter · CallExecutor · SessionManager · RunRecorder
                     │
Workflow        AST · DSL parser/formatter · expression · validator · planner
                     │
Capability      manifest · registry · driver chain · pre/postconditions
                     │
Drivers         mock · cli · desktop(ac-agent) · console · vision
                     │
Cadence         OrCAD X · Allegro · Router · 批处理工具
```

依赖规则：

| 模块 | 可以依赖 | 禁止依赖 |
|---|---|---|
| `contracts` | 标准库 | 其他模块 |
| `workflow` | contracts | drivers、engine、apps |
| `capability` | contracts、model | engine、apps |
| `drivers` | contracts、model | workflow、engine、apps |
| `apps` | contracts、drivers、process | engine、cli |
| `engine` | contracts、workflow、capability、driver 接口 | apps 具体实现 |
| `application` | contracts、workflow、engine、capability | cli |
| `cli` | application、workspace | 不复制业务逻辑 |

Engine 不 include 任何 Cadence 软件知识。软件差异由 capability manifest、`apps/<app>/app.json`、locator 和 driver 参数承载。

## 2. 目录映射

| 目录 | 职责 |
|---|---|
| `include/ac/contracts`、`src/contracts` | JSON 值/解析/序列化、AST、capability/app/locator/run/plan/error 模型 |
| `include/ac/workflow`、`src/workflow` | DSL 词法/语法、formatter、表达式求值、validator、planner |
| `include/ac/capability`、`src/capability` | capability/app/locator 注册表、driver 链解析、CLI 命令索引 |
| `include/ac/drivers`、`src/drivers` | 驱动接口、进程执行、mock/cli/desktop/console/vision |
| `include/ac/apps`、`src/apps` | 需要多步编排的软件运行时（Router） |
| `include/ac/engine`、`src/engine` | scope、解释器、调用执行、会话、记录器 |
| `include/ac/application`、`src/application` | workspace、workflow/run 服务、facade、doctor、init、file 工具 |
| `include/ac/tui`、`src/tui` | 跨平台行编辑器、历史、Tab 补全、ANSI 颜色 |
| `include/ac/cli`、`src/cli` | 参数、命令、动态 capability 分发、shell、补全脚本、输出 |
| `agents/` | `ac-agent.exe`：Win32 / UI Automation 代理 |
| `packs/<id>/` | 可随工作区安装的插件。清单声明 suite，应用和 capability 沿用现有注册表 |

## 3. 运行流程

```text
Workspace::discover
  └─ 加载 config.json、capabilities/、apps/、locators/、drivers、runtimes、packs/
WorkflowService::load
  └─ workflow.json → WorkflowDoc(AST)
WorkflowService::validate
  └─ schema/作用域/类型/capability/driver 检查
WorkflowService::plan
  └─ ExecutionPlan：每个 call 的 driver 候选、选中项、产物、警告
RunService::start
  ├─ 建 runs/<id>/、写 plan.json
  ├─ SessionManager、RunRecorder
  └─ Interpreter
       └─ CallExecutor
            ├─ 补默认参数、检查 requires
            ├─ Mock 或 app runtime 或 driver 链
            ├─ 逐级尝试、写 ui-trace
            ├─ 执行 verify
            └─ 绑定 outputs 到 workflow 变量
       └─ 控制流：let/if/foreach/try/wait/assert/fail/emit
```

`RunService::start_suite` 从案例清单生成调用计划，按顺序使用同一个 `CallExecutor` 执行各项检查，并通过 `RunRecorder` 写入批次记录。单项调用与 `.cflow` 调用使用相同的 capability 契约。

## 4. 会话模型

GUI 自动化是有状态会话，不是一次性命令：

```text
launching → product-choice → main-window → design-loaded
                 ↑                ↓
               modal ←──────── busy
                 ↓
              closing → closed
```

当前实现把 driver 返回的 `session` 对象（含 `__session`、`app`、`state`、窗口句柄）写入 `SessionManager`，持久化为 `session.json`。表达式：

- `app.state` 读取会话状态；
- `app.ready(timeout: 90s)` 在 `wait` 中轮询，直到状态为 `ready/design-loaded/main-window` 或超时。

driver 可以继续细化状态（`busy`、`modal`），workflow 不需要知道检测信号。

## 5. Driver 阶梯

| 优先级 | kind | 形态 | 当前状态 |
|---|---|---|---|
| 1 | `console` | SKILL / Tcl 命令通道 | 扩展点（占位） |
| 2 | `desktop` | Win32 + UI Automation（`ac-agent.exe`） | launch/capture/close/wait/menu/uia/type 和验证配方 |
| 3 | `vision` | 模板 / OCR（MaaFramework 等） | 扩展点（占位） |
| 4 | `cli` | 批处理进程（report/artwork/nctape/…） | 已实现 |
| 5 | `mock` | 契约测试、无 Cadence 运行 | 已实现 |

capability 的 `drivers` 数组按 `priority` 排序；planner 只读探测，执行器按顺序尝试，失败写 `ui-trace` 并回退。`--mock` 只保留 mock driver。

## 6. 证据与可观测性

每次 run 固定产出：

| 文件 | 内容 |
|---|---|
| `plan.json` | 解析后的调用树、driver 候选/选中、预期产物、警告 |
| `events.jsonl` | run/call/emit/skip 等业务事件 |
| `ui-trace.jsonl` | 每次 driver 尝试的 driver、kind、状态、耗时、置信度 |
| `session.json` | 会话快照 |
| `run.json` | 汇总、错误、产物 |
| `suite-result.json` | 验证批次的案例、实际测量值和判定统计 |
| `artifacts/` | 驱动产物；批处理工具可能写在其工作目录 |

失败时可以从 `run.json -> errors -> code` 定位到层，再查 `ui-trace.jsonl` 的 driver/locator/attempt。

## 7. 并发与隔离

- 同一交互桌面的 GUI 输入必须串行；当前 run 内天然串行。
- PCB 验证批次持有 Windows 会话级互斥锁。检查以独立工作副本启动，用 Windows Job Object 限定窗口操作和进程清理的范围。
- CLI/批处理步骤可按文件并行（foreach 的顺序执行是安全默认，后续可加 `parallel` 非 GUI 节点）。
- 横向扩展靠多 Windows 会话/VM，不在单桌面追求 GUI 并行。
- Router 运行时在启动 `specctra` 的同时用 agent 线程选择产品窗口。

## 8. 安全边界

- Workflow 不能执行任意代码；复杂逻辑只能通过已注册 capability（例如 `script.run`，当前未开放）。
- 表达式只允许白名单函数（`join`、`exists`、`glob`、`env` 等），无反射、无任意外部 I/O。
- 路径默认要求绝对路径；输出目录在调用前由 capability 的 `out` 参数创建。
- CLI 删除 workflow 需要 `--force`。
- `ac-agent` 作为独立进程，权限与目标 Cadence 进程一致；非交互会话下会明确失败。

## 9. 扩展点

| 需求 | 改动 |
|---|---|
| 新增一个 Cadence 功能 | 新增 `capabilities/<id>/capability.json`；必要时补 driver action/参数 |
| 新增一个软件 | 新增 `apps/<app>/app.json` + locators + capability pack；不改 engine |
| 新增一种传输 | 实现 `IDriver` 并注册到 `make_default_drivers` |
| 新增需要多步编排的软件逻辑 | 验证类 GUI 流程使用插件配方，其他软件运行时可注册 `AppRuntime` |
| 新增 CLI 视图 | 只调用 Application 服务，不写业务分支 |
| 新增 MCP 工具 | 复用 Application 服务，不 shell out 到 CLI |

## 10. 取舍

- **AST 落盘、DSL 投影**：CLI 编辑不需要维护带注释的 CST；注释映射为节点 `note`。
- **不做图灵完备 DSL**：`if/foreach/try/wait/assert/fail/emit` 冻结为 v1 节点集合。
- **错误策略**：`defaults.on_error: continue` 会在节点边界记录错误并继续；`stop` 立即失败；`pause` 当前按 `stop` 处理（CLI 无交互暂停）。局部恢复用 `try/on error`。
- **验证配方可无人值守执行**。窗口状态和本次生成的产物共同提供完成信号，异常时记录界面证据并清理进程。
- **Windows 专属驱动隔离**：核心可在 Linux 编译并用 mock 全量测试；Windows 代码只在 `_WIN32` 和 `agents/` 中出现。
