# Capability 契约

Capability 是 workflow 与传输之间的唯一合同。Workflow 只写 `call <id>(...)`；参数、输出、前置/后置条件、driver 优先级和证据都在 `capabilities/<id>/capability.json`。

## 1. Manifest

```json
{
  "schemaVersion": "1.0",
  "uid": "cap-allegro-report-drc",
  "id": "allegro.report.drc",
  "name": "Allegro DRC report",
  "version": "2.0.0",
  "appliesTo": { "app": "allegro", "versions": ["25.1-*"] },
  "params": {
    "input": { "type": "file", "extensions": [".brd"], "required": true },
    "out": { "type": "file", "extensions": [".txt"], "required": true }
  },
  "outputs": {
    "report": { "type": "file", "extensions": [".txt"], "required": true }
  },
  "requires": [],
  "drivers": [
    {
      "id": "cli",
      "kind": "cli",
      "priority": 10,
      "action": "exec",
      "with": {
        "tool": "report",
        "args": ["-v", "drc", "{input}", "{out}"],
        "expect": ["{out}"],
        "report": "{out}"
      }
    },
    { "id": "mock", "kind": "mock", "priority": 100 }
  ],
  "verify": ["file_exists(outputs.report)"],
  "evidence": ["trace"]
}
```

字段：

| 字段 | 说明 |
|---|---|
| `uid` | 稳定身份；workflow 引用 capability 使用 `id`，uid 用于迁移/审计 |
| `appliesTo` | app id + 版本范围 |
| `params` / `outputs` | 类型化端口；`file` 可带 `extensions` |
| `requires` | 调用前表达式；失败为 `C101`，不进入 driver |
| `drivers` | 有序候选；`priority` 越小越先试 |
| `verify` | 调用后表达式；失败为 `C103` |
| `evidence` | 期望的证据类型（trace、截图、产物） |
| `mock` | mock 驱动的输出覆盖值 |
| `cli` | 可选：命令路径、别名、是否可直接运行、位置参数、是否隐藏 |

### 1.1 CLI 命令

`cli` 让 capability 自带命令行入口；`ac` 启动时汇总成命令树：

```json
"cli": {
  "command": ["allegro", "gerber"],
  "aliases": ["pcb gerber"],
  "summary": "Export Allegro Gerber artwork",
  "standalone": true,
  "positional": ["input"]
}
```

- `command`：2–3 段路径，首段是 app/领域分组。
- `standalone: true`：可直接运行；`false`：只保留名称，标记为 workflow-only。
- `positional`：允许用位置参数传入的端口名（最多一个）。
- 命令路径不得占用保留名；冲突在加载时报告，`ac capability lint` 可见。
- 参数、输出、默认值和扩展名仍以 `params` / `outputs` 为准。

```bash
ac allegro gerber board.brd --out out/board --mock
ac router autoroute lesson1.dsn --strategy strategies/my-strategy.json
ac capability run cadence.router.autoroute --input lesson1.dsn --mock
```

## 2. Driver 动作与 `with` 模板

`drivers[].with` 是 driver 级默认参数；用户传入的同名参数优先。字符串中的 `{param}` 会用已合并的参数展开：

```json
"with": {
  "tool": "artwork",
  "args": ["{input}"],
  "cwd": "{out}",
  "expect": ["photoplot.log"],
  "log": "{out}/photoplot.log"
}
```

`{input}`、`{out}` 等来自 capability 参数；`tool` 会在 app 的 `executables` 中查找（也支持 `CADENCE_ROOT` 搜索）。

### desktop

| action | 参数 | 行为 |
|---|---|---|
| `launch` | `input`/`args`、`exe`、`waitTitle`、`productDialog`、`productStrategy` | 启动进程，选择产品，等待主窗口；返回 `session` |
| `capture` | `hwnd` 或 `window`/`title`、`out`、`source` | 截图到 `out` |
| `close` | `hwnd` 或 session | `WM_CLOSE` |
| `wait` | `title`、`process` | 等待窗口出现 |
| `menu` | `path`，例如 `File/Export/Gerber` | 逐级点击菜单 |
| `uia` | `name`、`id`、`type`、`path`、`index`、`mode` | UIA 点击/Invoke |
| `type` | `text` | 向窗口发送 Unicode 文本 |
| `verification` | `input`、`out`，由 manifest 引用配方 | 在独立工作副本运行多步 Windows GUI 验证并写出判定报告 |

### cli

`action: exec`，参数：`tool`、`args`、`cwd`、`env`、`expectExit`、`expect`（文件/通配）、`stdoutFile`、`stderrFile`、`stdin`。

- `tool` 解析顺序：绝对路径 → app `executables[tool]` → `CADENCE_ROOT/tools/bin[/32bit]`。
- `cwd` 会自动创建。
- `expect` 支持 `*`/`?` 通配；缺失输出为 `C006`。
- 总是写 `stdout`/`stderr` 文件；capability 输出同名参数会被映射。

### console / vision

保留的传输扩展点；当前 build 中 `console` 为 degraded、`vision` 为 unavailable，planner 会显示并回退到其他 driver。

### mock

Mock 是显式契约测试，不会作为生产环境的静默回退：只有 `--mock`（或 `config.mock=true`）时才会被选中。无 Cadence 的普通运行会以 `C107 no usable driver` 失败，而不是伪造成功。

无 Cadence 环境下的契约执行：

- `session` 输出生成 `mock-xxxx` 会话，状态 `ready`；
- 文件/目录输出按 `out` 参数或 `artifacts/` 生成占位文件（PNG 为合法 1×1 图片）；
- `number` 默认 `completion=100`、`unconnected=0`、`vias=123`；可用 manifest 的 `mock` 覆盖；
- `AC_MOCK_FAIL=<capability-id>` 或 `*` 可注入失败，用于测试回退/错误路径。

## 3. 后置校验

`verify` 表达式中可使用：

- `outputs.<name>`：本次调用输出；
- 同名输出变量；
- 全部白名单函数（`file_exists`、`file_size`、`exists` 等）。

示例：

```json
"verify": [
  "file_exists(outputs.report)",
  "file_size(outputs.report) > 0"
]
```

## 4. 内置能力目录

| capability | app | 传输 | 输出 |
|---|---|---|---|
| `orcad.open` | orcad | desktop / mock | `session`, `window` |
| `orcad.snapshot` | orcad | desktop / mock | `image` |
| `orcad.close` | orcad | desktop / mock | `closed` |
| `allegro.open` | allegro | desktop / mock | `session`, `window` |
| `allegro.snapshot` | allegro | desktop / mock | `image` |
| `allegro.close` | allegro | desktop / mock | `closed` |
| `allegro.report.drc` | allegro | cli / mock | `report` |
| `allegro.export.gerber` | allegro | cli / mock | `log`, `directory` |
| `pcb.report` | allegro | cli / mock | `report` |
| `pcb.export.artwork` | allegro | cli / mock | `log`, `directory` |
| `pcb.export.drill` | allegro | cli / mock | `log` |
| `pcb.export.ipc2581` | allegro | cli / mock | `xml` |
| `pcb.database.check` | allegro | cli / mock | `stdout` |
| `cadence.router.autoroute` | router | app runtime / mock | `route`, `status`, `completion`, `unconnected`, `vias`, `selectedProduct` |
| `desktop.capture` | allegro | desktop / mock | `image` |

### PCB 验证插件

插件提供 `cadence.verify.<check>`。输入为 `.acverify` 案例，输出包括 `verdict`、`report`、产物路径和可用的 `metrics`。板内检查 ID 如下。

| 应用 | 检查 ID |
|---|---|
| Allegro X PCB Editor | `drc`、`dfm`、`connectivity` |
| Capture Design Sync | `netlist` |
| Allegro X / Sigrity Aurora | `impedance`、`crosstalk`、`return-path`、`ir-drop` |
| Capture / PSpice | `pspice` |

`.cflow` 中可检查 `result.verdict`，把 `fail` 或 `error` 纳入工作流自己的停止条件。批次入口会自动汇总判定。实验环境、项目配置及验证进展见[插件手册](../packs/pcb-verification/README.md)。

## 5. Router 的特殊性

Router 需要“编译策略 → 启动 specctra → 选择产品 → 解析 `.sts/.did`”多步编排，因此由 `AppRuntime`（而不是单个 driver action）实现。它仍然只暴露一个 capability：

```text
call cadence.router.autoroute(input: board, out: out, strategy: "router-autoroute") as routed
assert routed.completion >= 99.9
```

策略文件在 `strategies/<name>.json`，包含 `unit`、`productChoice` 和 stages；编译结果写到工作目录的 `router.do`。结果写入 `router-result.json` 并映射到 outputs。未来接其他布线器时，只换 capability/driver，不改解释器。

## 6. 版本与健康度

- capability、app、locator 都带版本字段；`plan` 会展示 driver 的 available/degraded/unavailable。
- `ac capability health` 输出每个 capability 的 driver 链状态。
- `ui-trace.jsonl` 记录每次尝试，便于做 drift detection 和成功率统计。
