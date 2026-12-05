# Capability 命令设计（提案）

> 无状态 capability 命令已实现，包括 `router autoroute`、Allegro 导出和 `verify <check>`。`verify` 在一次调用中建立并清理自己的桌面会话。用法见[PCB 验证批次](CLI.md#64-pcb-验证批次)。
> 命令契约以 `docs/CLI.md` 为准；本文解释 capability 命令的设计理由、清单字段和实现落点。
> 已确认：命令采用**顶层 app 分组**；直接命令行调用**只开放无状态能力**；需要活动 GUI 会话的能力（open/close/snapshot）暂不直接开放，后续单独研究。

## 1. 两层命令

CLI 分成两层，职责不同：

| 层 | 命令 | 归属 | 变化频率 |
|---|---|---|---|
| 系统层 | `ac file …`、`ac workflow …`、`ac run …`、`ac exec`、`ac session …`、`ac capability …`、`ac app …`、`ac config …`、`ac doctor`、`ac init`、`ac completion`、`ac debug …`、`ac mcp …` | 核心，手写 | 稳定 |
| 业务层 | `ac router autoroute …`、`ac allegro gerber …` | capability 清单声明，`ac` 动态生成 | 随能力包增加 |

系统层沿用现有命令，不因新增软件而改动。业务层不是第二套执行器：一条 business 命令会被编译成一个单节点的临时 workflow，走现有的 validator → planner → interpreter → CallExecutor 链路。因此 driver 阶梯、`--mock`、verify、事件、产物、退出码、`--json` 行为都与 `ac run` 完全一致。

```text
ac router autoroute lesson1.dsn
        │
        ├─ 解析 command path：["router", "autoroute"]
        ├─ 绑定参数：input=lesson1.dsn, out=<run>/out
        ├─ 合成 WorkflowDoc：一个 call 节点
        └─ RunService::start_document(...)
              ├─ plan.json
              ├─ events.jsonl / ui-trace.jsonl
              ├─ 驱动链、verify、产物
              └─ run.json
```

## 2. 命令形状

命令路径由 capability 清单显式声明，不强制从 capability id 推导。

```text
ac <group> <verb> [<positional>] [options]
```

- 第一段是 app/领域分组（`router`、`allegro`、`orcad`），后 1–2 段是动作。
- 路径只有 2–3 段，保持命令树浅、可补全。
- 别名可以跨分组，例如 `pcb artwork` 指向 `allegro artwork`。
- 没有声明 `cli.command` 的 capability 不生成业务命令，只能通过 `ac capability run <id>` 调用。

示例：

```bash
# 无状态能力：直接跑，生成一次 run 的证据
ac router autoroute lesson1.dsn
ac router autoroute lesson1.dsn --out runs/lesson1 --strategy router-autoroute
ac router autoroute lesson1.dsn --strategy strategies/my-strategy.json

ac allegro gerber board.brd --out out/board --layers TOP --layers BOTTOM
ac allegro drc board.brd --out out/drc.txt
ac allegro check board.brd --out out/check
ac allegro report board.brd --kind bom --out out/bom.txt

# 通用入口：任何被标记为 standalone 的能力都能这样调
ac capability run cadence.router.autoroute --input lesson1.dsn --mock

# 发现
ac
ac allegro
ac allegro gerber --help
ac capability commands --json
ac capability which allegro gerber
```

## 3. 清单声明

在 `capability.json` 中增加 `cli` 块。capability 自己提供命令名、摘要、位置参数和是否可直接运行。

```json
{
  "id": "cadence.router.autoroute",
  "cli": {
    "command": ["router", "autoroute"],
    "aliases": ["router route"],
    "summary": "对 .dsn 设计执行自动布线，输出 .rte/.sts 与完成率",
    "standalone": true,
    "positional": ["input"]
  }
}
```

字段：

| 字段 | 必填 | 说明 |
|---|---|---|
| `command` | 是（要暴露时） | 2–3 段命令路径，首段为分组 |
| `aliases` | 否 | 其他完整命令路径，例如 `["pcb artwork"]` |
| `summary` | 否 | 一行帮助；缺省用 capability `name` |
| `standalone` | 是 | `true` 才能直接命令行运行；`false` 仅保留命令名，标记为 workflow-only |
| `positional` | 否 | 允许用位置参数传入的端口名，最多一个；该端口仍需是 scalar 类型 |
| `hidden` | 否 | 不在帮助中展示，但仍可通过 `ac capability run` 调用 |

参数与输出的类型、是否必填、默认值、扩展名继续以 capability 的 `params` / `outputs` 为准，不在 `cli` 块重复。

`standalone: false` 的能力仍然声明命令路径，用于**占名**和帮助展示：

```json
{
  "id": "allegro.open",
  "cli": {
    "command": ["allegro", "open"],
    "standalone": false
  }
}
```

这样 `ac allegro` 会把它列在 “workflow only” 区，但 `ac allegro open` 会明确提示应通过 workflow 使用，而不是暴露一个半成品会话。

## 4. 内置能力映射

| capability | 命令 | 直接运行 |
|---|---|---|
| `cadence.router.autoroute` | `router autoroute` | 是 |
| `allegro.report.drc` | `allegro drc` | 是 |
| `allegro.export.gerber` | `allegro gerber`（别名 `pcb gerber`） | 是 |
| `pcb.export.artwork` | `allegro artwork`（别名 `pcb artwork`） | 是 |
| `pcb.export.drill` | `allegro drill` | 是 |
| `pcb.export.ipc2581` | `allegro ipc2581` | 是 |
| `pcb.database.check` | `allegro check` | 是 |
| `pcb.report` | `allegro report` | 是 |
| `allegro.open` / `allegro.close` / `allegro.snapshot` | `allegro open|close|snapshot` | 否（workflow only） |
| `orcad.open` / `orcad.close` / `orcad.snapshot` | `orcad open|close|snapshot` | 否（workflow only） |
| `desktop.capture` | `desktop capture` | 否（底层传输，保留给 `debug`） |

`pcb.*` 的 `app` 都是 `allegro`，所以统一落在 `allegro` 分组；`pcb` 只作为别名存在，不另建一棵命令树。

## 5. 参数绑定

### 5.1 类型映射

| capability 端口类型 | CLI 形式 |
|---|---|
| `file`、`path`、`image`、`directory`、`string` | `--name <value>` |
| `number` | `--name <number>` |
| `bool` | `--name`（true）、`--no-name`（false）、`--name=false` |
| `list` | 重复 `--name <value>`，例如 `--layers TOP --layers BOTTOM` |
| `map` / JSON | `--name '<json>'`，也支持 `--param name='<json>'` |

命名转换：端口名保持原样，camelCase 转 kebab-case，例如 `selectedProduct` → `--selected-product`。

### 5.2 位置参数

只有清单声明了 `positional` 时，命令路径之后的第一个自由 token 才绑定到该端口：

```text
ac router autoroute lesson1.dsn
```

同时给位置参数和对应 `--input` 视为用法错误。未声明位置参数的端口必须用 flag 传入。

### 5.3 默认值与校验

- 必填缺失：退出码 `2`，错误信息列出端口类型和允许的扩展名。
- 文件扩展名不符：退出码 `2`，在启动任何进程前失败。
- 未知选项：退出码 `2`，不做静默忽略。
- scalar 端口重复传参：最后一次为准还是报错？选择**报错**，避免脚本拼参数时悄悄覆盖；`list` 端口除外。
- `out` 目录/文件的默认值：直接在 CLI 运行时，若省略，则落到本次 run 的 `out/` 下：
  - 目录型 `out` → `<run>/out`
  - 文件型 `out`（有声明扩展名）→ `<run>/out/<command>.<ext>`
  - 这是 CLI 语法糖，不改变 capability 契约；workflow 中仍按原规则要求必填。
- 文件输入在绑定前转绝对路径，与 `ac run --input` 一致。
- 全局选项始终可用：`--home`、`--json`、`--mock`、`--verbose`、`-h/--help`、`-V/--version`。

### 5.4 两阶段解析

现有参数解析器有一份硬编码的布尔选项表，不适合动态命令。业务命令采用两阶段解析：

1. 从 argv 前部解析出最长匹配的命令路径（2–3 段），剩余 token 交给第二阶段。
2. 用 capability 的 `params` 类型表重新解析：bool 端口识别为无值 flag，其余端口吃下一个 token；未知选项报错。

系统层命令继续使用现有解析器，不受影响。

## 6. 执行与证据

直接调用生成一个临时 workflow：

```text
id:   cli-<group>-<verb>          例如 cli-router-autoroute
uid:  cli-<random>
body: 一个 call 节点，参数来自 CLI 绑定
```

run 目录、文件与 workflow run 相同：

```text
runs/20261129_134725_cli-router-autoroute_a88f55/
  plan.json
  events.jsonl
  ui-trace.jsonl
  session.json
  run.json
  artifacts/
```

`--plan`（等价 `--dry-run`）只解析并展示，不执行、不建 run 目录：

```text
$ ac router autoroute lesson1.dsn --mock --plan
capability: cadence.router.autoroute
input: /abs/lesson1.dsn
out: runs/<plan>/out
drivers:
  cli   available
  mock  opt-in (--mock)
outputs:
  route        file (.rte)
  status       file (.sts)
  completion   number
```

成功输出（人类可读）：

```text
run 20261129_134725_cli-router-autoroute_a88f55: succeeded
  capability: cadence.router.autoroute
  completion: 100  unconnected: 0  vias: 123
  artifact: runs/.../out/lesson1.rte
  artifact: runs/.../out/lesson1.sts
```

`--json` envelope 与现有 run 一致，并增加 `capability`、`command`、`outputs`：

```json
{
  "ok": true,
  "data": {
    "capability": "cadence.router.autoroute",
    "command": "router autoroute",
    "runId": "20261129_134725_cli-router-autoroute_a88f55",
    "status": "succeeded",
    "outputs": {
      "route": ".../lesson1.rte",
      "status": ".../lesson1.sts",
      "completion": 100,
      "unconnected": 0,
      "vias": 123
    },
    "artifacts": [".../lesson1.rte", ".../lesson1.sts"]
  }
}
```

退出码沿用现有约定：`0` 成功、`2` 用法错误、`10` 校验/verify 失败、`20` 执行失败、`30` 环境或驱动不可用。

## 7. 帮助与发现

```text
$ ac
auto-cadence 0.1.0 - intent-first Cadence automation

System:
  file       select input files for workflows
  workflow   author, validate, format and plan workflows
  run        execute workflows and inspect runs/artifacts
  capability inspect capability contracts
  app        inspect app profiles and drivers
  session    inspect and close live sessions
  config     workspace configuration
  doctor     environment diagnostics
  init       initialize a workspace
  completion print shell completion
  debug      agent and UI automation diagnostics
  mcp        MCP server (planned)

Capabilities:
  router     Allegro Router            router autoroute
  allegro    Allegro PCB Editor        drc, gerber, artwork, drill, ipc2581, check, report
  orcad      OrCAD X                   (workflow only: open, close, snapshot)
```

```text
$ ac allegro
allegro - Allegro PCB Editor

RUNNABLE
  drc        DRC report
  gerber     Gerber export
  artwork    Gerber artwork
  drill      Excellon drill
  ipc2581    IPC-2581 export
  check      Database check
  report     PCB report

WORKFLOW ONLY
  open, close, snapshot
```

```text
$ ac allegro gerber --help
Allegro Gerber export

USAGE
  ac allegro gerber [input] --out DIR [--layers LAYER ...] [--mock] [--json]

PARAMS
  input     file (.brd)        required
  out       directory          required (default: <run>/out)
  layers    list               optional

OUTPUTS
  log         file (.log)
  directory   directory

DRIVERS
  cli    available
  mock   opt-in (--mock)

EXAMPLES
  ac allegro gerber board.brd --out out/board
  ac allegro gerber board.brd --out out/board --layers TOP --layers BOTTOM
```

机器可读发现：

```text
ac capability commands [--json]
ac capability which <command...>
ac capability run <id> ...
ac capability lint
```

`capability commands --json` 返回命令路径、capability id、是否可直接运行、参数/输出摘要，供脚本、补全和未来的 MCP 工具生成复用。

## 8. 冲突与版本

加载 workspace 时校验命令表：

- 保留首段：`file`、`workflow`、`wf`、`run`、`exec`、`session`、`capability`、`cap`、`app`、`config`、`doctor`、`init`、`completion`、`debug`、`help`、`version`、`mcp`、`artifact`、`shell`。
- 命令路径与别名全局唯一；重复时**两个都不注册**，`doctor` / `capability lint` 报错，避免随机覆盖。
- 路径段只允许小写字母、数字、连字符；深度 2–3。
- `standalone: true` 但缺少 `cli.command` → lint 错误。
- `positional` 指向不存在的端口、或端口不是 scalar → lint 错误。
- 命令路径是 capability 的公开契约；改名需要提升 capability 版本。旧路径可作为 alias 保留一个版本周期。

## 9. 与 workflow 的边界

- 直接命令面向**一次调用完成**的操作：自动布线、报告、Gerber/钻孔/IPC 导出、数据库检查。
- 需要活动 GUI 会话的 open/close/snapshot 继续只作为 workflow 步骤；会话生命周期、清理和 verify 由 workflow 负责。
- 多步、多文件、条件与重试仍写在 workflow 里。业务命令不是脚本语言，只支持一次 capability 调用。
- workflow 的 `step add` / `--call` 仍使用 capability id；业务命令名只是入口，不改变 workflow 的引用方式。
- 后续若要支持有状态直接调用，可在此模型上增加 `--session` / `session serve`；`standalone` 字段已经为此留了口子。

## 10. 实现落点

| 层 | 改动 |
|---|---|
| `model` | `CapabilityCli`，解析 `capability.json -> cli` |
| `capability` | `CommandIndex`：扁平化命令/别名、保留名检查、最长路径匹配、冲突诊断 |
| `application` | `RunService::start_capability()`：合成单节点计划、创建 run 目录、绑定默认 `out`、执行并返回 outputs |
| `cli` | 动态分发、两阶段参数解析、`capability commands|which|run|lint`、`--plan`、帮助生成 |
| `tui` | 跨平台行编辑器、历史、Tab 补全、y/n 确认、ANSI 颜色 |
| `shell` | `ac shell` / 无参数进入；`open <workflow>` 上下文与相对命令 |
| `schema` | `capability.schema.json` 增加 `cli` 定义 |
| `tests` | 命令索引、参数绑定、SHA-256、文件工具、shell 翻译、补全、直接能力运行、非 standalone 拒绝 |
| `docs` | `CLI.md`、`CLI-CAPABILITY-COMMANDS.md`、`STATUS.md`、`README.md` |

已落地：

1. 命令索引与 `capability commands/which/lint`。
2. `RunService::start_capability` + `--plan` + 默认 `out`。
3. 动态帮助、非 standalone 拒绝、`doctor` 命令检查。
4. 内置 capability 的 `cli` 块与 mock 回归。
5. 交互式 shell、行编辑、Tab 补全、`ac completion` 脚本。

## 11. 验收标准

```bash
ac capability commands --json | jq '.[] | select(.runnable) | .command'
ac router autoroute testdata/lesson1.dsn --mock
ac router autoroute testdata/lesson1.dsn --mock --json
ac allegro gerber testdata/board_a.brd --out runs/gerber --mock
ac allegro drc testdata/board_a.brd --out runs/drc.txt --mock
ac allegro open testdata/board_a.brd        # 明确报错：workflow only
ac capability run cadence.router.autoroute --input testdata/lesson1.dsn --mock
ac capability lint
ac doctor
```

验收点：命令自动出现、帮助由 manifest 生成、参数校验在启动进程前完成、每次直接调用都有完整 run 目录、`--mock` 下所有无状态能力可跑、非 standalone 能力被明确拒绝、现有 `workflow` / `run` 命令行为不变。
