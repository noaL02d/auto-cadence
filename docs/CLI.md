# CLI

`ac` 是 auto-cadence 的唯一命令行入口。本文档定义 v2 的目标交互契约：命令树、参数绑定、输出、退出码和帮助行为。

> 状态说明：标 **计划** 的命令是已经确定、但尚未实现的目标交互；其余为当前已实现。实现进度见 `docs/STATUS.md`。`docs/CLI-CAPABILITY-COMMANDS.md` 只解释 capability 命令的设计理由和清单字段，命令契约以本文档为准。

## 命令总览

| 命令 | 职责 | 主要子命令 | 状态 |
|---|---|---|---|
| `ac file` | 选择 workflow 的输入文件 | `view` `add` `del` `clear` `open` | 已实现 |
| `ac workflow` | 编排文档 | `list` `cat` `view` `create` `rename` `delete` `fmt` `apply` `validate` `plan` `test` `step` `var` `open` `select` `close` | 已实现 |
| `ac exec` | 用当前文件队列执行 workflow | — | 已实现 |
| `ac <app>` | 业务动作，由 capability 动态生成 | `router autoroute`、`allegro gerber` 等 | 已实现 |
| `ac run` | 执行 workflow 与查看证据 | `start` `list` `status` `events` `cancel` `artifacts` `artifact` `resume` | 部分（`resume` 计划） |
| `ac session` | 活动软件会话 | `list` `show` `close` `clean` `attach` | 部分（`attach` 计划） |
| `ac capability` | 能力目录与契约 | `list` `view` `health` `commands` `which` `run` `lint` | 已实现 |
| `ac app` | 已安装软件档案 | `list` `view` `probe` `locators` | 已实现 |
| `ac config` | 工作区设置 | `list` `get` `set` `unset` | 已实现 |
| `ac doctor` | 环境诊断 | — | 已实现 |
| `ac init` | 初始化工作区 | — | 已实现 |
| `ac completion` | shell 补全脚本 | `bash` `zsh` `fish` `powershell` | 已实现 |
| `ac shell` | 交互式 CLI | — | 已实现 |
| `ac debug` | 开发者诊断（默认不出现在帮助中） | `probe` `windows` `uia` `screenshot` `agent` | 已实现 |
| `ac mcp` | MCP server（预留） | `serve` | 计划 |

`ac artifact list|read` 是 `ac run artifacts|artifact` 的兼容别名，保留一个版本后移除。

## 1. 通用约定

### 1.1 调用形式

```text
ac [全局选项] <命令> [命令选项]
ac <app> <动作> [位置参数] [选项]
```

全局选项可以放在命令前后的任意位置。`--` 之后的 token 一律当作位置参数，不再解析为选项。

没有子命令时的行为分两类：

- **操作型命令**（`workflow`、`run`、`file`）打印命令帮助。
- **目录型命令**（`capability`、`app`、`session`）默认执行 `list`。
- `ac <app>` 打印该 app 的命令分组帮助。
- `ac run <workflow>` 是 `ac run start <workflow>` 的简写；`ac run` 单独出现时打印帮助。
- `ac` 不带任何命令且 stdin/stdout 是终端时，进入交互式 shell（见 7.1）；非终端环境打印帮助。

### 1.2 全局选项

| 选项 | 说明 |
|---|---|
| `--home <dir>` | 工作区根目录；默认取 `AC_HOME`，否则从当前目录向上查找 |
| `--json` | 输出机器可读 JSON envelope；错误也以 JSON 返回 |
| `--mock` | 只使用 mock driver 链；不安装 Cadence 也能跑 |
| `--verbose` | 在 stderr 输出额外诊断信息 |
| `-h`, `--help` | 打印当前命令帮助 |
| `-V`, `--version` | 打印版本 |

### 1.3 输出与退出码

人类可读输出写 stdout，诊断和错误写 stderr。`--json` 时 stdout 只包含一个 JSON 文档。

成功：

```json
{ "ok": true, "data": { } }
```

失败：

```json
{
  "ok": false,
  "exitCode": 20,
  "error": {
    "category": "runtime",
    "code": "R300",
    "message": "...",
    "driver": "optional",
    "locator": "optional"
  }
}
```

退出码：

| 码 | 含义 | 典型场景 |
|---|---|---|
| `0` | 成功 | 命令完成、校验通过 |
| `2` | 用法错误 | 未知命令/选项、缺少必填参数、扩展名不符 |
| `10` | 校验或验收失败 | `validate` 有错误、`fmt --check` 未格式化、verify 未通过 |
| `20` | 执行失败 | driver 执行失败、workflow 运行失败 |
| `30` | 环境或 I/O 错误 | 找不到 run、文件不存在、agent/Cadence 不可用 |

### 1.4 帮助

```text
ac
ac help
ac help <命令路径>
ac <命令路径> --help
```

- `ac` 和 `ac help` 打印主命令总览。
- `ac help router autoroute` 与 `ac router autoroute --help` 等价。
- 动态命令的帮助由 capability 清单生成：参数、输出、driver 和示例都来自清单，不手写。
- `--json` 不改变帮助输出；机器可读的命令元数据用 `ac capability commands --json`。

未知命令会给出最接近的建议：

```text
usage: unknown command 'wrokflow'
did you mean 'workflow'?
run 'ac help' to see all commands
```

### 1.5 命令解析顺序

1. 核心命令和别名：`file`、`workflow`/`wf`、`run`、`session`、`capability`/`cap`、`app`、`config`、`doctor`、`init`、`completion`、`debug`、`help`、`version`、`mcp`。
2. 动态命令：在当前工作区声明的 capability 命令中做**最长路径匹配**（含别名）。
3. 只匹配到 app 分组：打印分组帮助。
4. 都不匹配：用法错误，退出码 `2`。

核心命令始终优先。capability 命令不得占用保留名，冲突在加载工作区时报告，两个冲突命令都不注册。

## 2. `file`：输入文件队列

`file` 负责把要处理的文件加入队列，再由 `exec` 交给 workflow。加入时统一转为绝对路径；队列保存在工作区根目录的 `.ac-state.json`。

### 2.1 `file view`

```text
ac file [view|list] [--json]
```

列出当前队列：序号、是否存在、大小、绝对路径。队列为空时给出下一步提示。

```text
$ ac file view
1  ok     42 B     D:\work\testdata\board_a.brd
2  ok     42 B     D:\work\testdata\board_b.brd
2 file(s) selected; run 'ac exec <workflow>'
```

`--json` 返回数组，每项包含 `index`、`path`、`exists`、`size`。

### 2.2 `file add`

```text
ac file add <path|dir|glob>... [--recursive] [--json]
ac file add                     # 从标准输入读取路径
```

- 可以一次给多个文件、目录或通配符（Windows 下也可用 `*.brd`）。
- 目录只加入受支持的扩展名；`--recursive` 递归子目录。
- 显式给出的文件若不支持扩展名会给出警告并跳过。
- 不带参数时从标准输入逐行读取路径，便于把资源管理器中的文件拖进终端或粘贴多行路径；空行结束。

```text
$ ac file add testdata
added 3 file(s); selected 3

$ ac file add --recursive D:\projects\boards
added 27 file(s); selected 30
```

`--json` 返回 `{ "added": 3, "selected": 3, "files": [...], "warnings": [...] }`。

### 2.3 `file open`

```text
ac file open [path] [--json]
```

打开 Windows 资源管理器（Linux 为 `xdg-open`）。不传路径时打开最后一个已选文件所在目录；传文件则定位并选中该文件。在资源管理器里挑好文件后，可以把文件拖进终端粘贴路径，再执行不带参数的 `ac file add` 批量加入。

### 2.4 `file del` / `file clear`

```text
ac file del <index|path>... [--json]
ac file clear [--json]
```

`del` 接受序号、绝对/相对路径或文件名；`clear` 清空队列。

### 2.5 `exec` 使用队列

```text
ac exec <workflow> [--mock] [--json]
ac exec [--mock] [--json]        # 已经选择 workflow 时
```

`exec` 用当前队列和指定 workflow 执行；在 `ac workflow open <id>` 会话中直接 `exec` 即使用当前 workflow。需要显式传输入时仍可使用 `ac run start <workflow> --input ...`。

## 3. `init`：初始化工作区

```text
ac init [dir] [--force] [--template minimal|allegro|router] [--no-packs] [--json]
```

- 默认目录为当前目录。
- 目录非空时拒绝执行；`--force` 允许覆盖已有文件，但不会删除无关文件。
- 创建 `config.json`、`workflows/`、`runs/`、`.gitignore`。
- 从 `AC_PACK_ROOT` 或可执行文件附近的分发目录复制内置的 `capabilities/`、`apps/`、`schemas/`、`strategies/` 和 `packs/`。`--no-packs` 跳过复制。
- `--template` 额外放入示例 workflow：`minimal` 用 mock 跑通一个 hello 流程，`allegro` 放入打开/关闭流程，`router` 放入自动布线流程。

输出示例：

```text
initialized workspace at D:\work\cadence
  config.json
  workflows/
  runs/
  capabilities/
  apps/
template: minimal
```

`--json` 返回 `{ "home": "...", "created": ["..."], "packs": ["..."], "template": "minimal" }`。

## 4. `workflow`：编排文档

```text
ac workflow list [--json]
ac workflow cat <id>
ac workflow view <id> [--mock] [--json]
ac workflow create <id> [--name <name>]
ac workflow rename <id> <new-id> [--name <name>]
ac workflow delete <id> --force
ac workflow fmt <id> [--check]
ac workflow apply <id> [file|-]
ac workflow validate <id> [--mock] [--strict] [--json]
ac workflow plan <id> [--input FILE ...] [--param k=v ...] [--mock] [--explain-drivers] [--json]
ac workflow test <id> [--input FILE ...] [--param k=v ...] [--json]
```

- `cat` 输出 DSL；`view` 输出 DSL 加校验结果和路径，`--json` 为对象。
- `create` 生成 `workflow.json` 和投影后的 `workflow.cflow`。
- `rename`、`step`、`var` 等编辑命令输出统一 diff；`--json` 返回 `{ "diff": "..." }`。
- `delete` 必须显式 `--force`。
- `fmt --check` 在 DSL 投影不是最新时退出 `10`。
- `apply` 从 stdin 读取时用 `-` 或省略文件名；首字符 `{` 按 JSON 解析，否则按 DSL。
- `validate` 有 error 时退出 `10`；`--strict` 时 warning 也退出 `10`。
- `plan` 不执行副作用，driver 探测只读；`--explain-drivers` 打印完整候选链。
- `test` 固定使用 mock，产物写入 `.test-runs/`，失败退出 `20`。

### 4.1 Step 编辑

```text
ac workflow step add <id> <step-id> --call <capability> [--arg name=value ...] [--as session] [--after step-id]
ac workflow step modify <id> <step-id> [--timeout 300s] [--note text] [--disable|--enable] [--as session] [--call cap] [--arg name=value ...]
ac workflow step move <id> <step-id> (--before|--after) <step-id>
ac workflow step delete <id> <step-id>
ac workflow step enable|disable <id> <step-id>
```

`--arg` 的值默认按字符串处理；以下形式按表达式解析：以引号、数字、`[`、`(` 开头，或为 `true/false/null`，或包含 `(`。也可以显式写 `--arg 'out=expr:join(out, "drc.txt")'`。

### 4.2 变量

```text
ac workflow var set <id> <NAME> <expression>
ac workflow var delete <id> <NAME>
ac workflow var list <id>
```

### 4.3 迁移

`ac workflow migrate` 对 v1 `profile.json` 明确报错。v2 只支持新模型，不提供自动迁移。

## 5. 业务动作：capability 命令

### 5.1 命令来源

业务命令由 capability 清单的 `cli` 块声明，`ac` 启动时汇总成命令树。新增能力包不需要改 CLI 代码。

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

- `command` 为 2–3 段路径，首段是 app/领域分组。
- `standalone: true` 才允许直接命令行运行；`false` 只保留命令名，标记为 workflow-only。
- `positional` 最多一个端口，且必须是 scalar 类型。
- `hidden: true` 不出现在帮助中，但仍可通过 `ac capability run` 调用。
- 参数、输出、默认值、扩展名仍以 `params` / `outputs` 为准。
- `router autoroute` 的 `strategy` 默认是 `router-autoroute`；既可以传 `strategies/` 下的策略名，也可以传自定义 `.json` 文件路径。

内置映射：

| capability | 命令 | 直接运行 |
|---|---|---|
| `cadence.router.autoroute` | `router autoroute` | 是 |
| `allegro.report.drc` | `allegro drc` | 是 |
| `allegro.export.gerber` | `allegro gerber`，别名 `pcb gerber` | 是 |
| `pcb.export.artwork` | `allegro artwork`，别名 `pcb artwork` | 是 |
| `pcb.export.drill` | `allegro drill` | 是 |
| `pcb.export.ipc2581` | `allegro ipc2581` | 是 |
| `pcb.database.check` | `allegro check` | 是 |
| `pcb.report` | `allegro report` | 是 |
| `allegro.open` / `allegro.close` / `allegro.snapshot` | `allegro open|close|snapshot` | 否（workflow only） |
| `orcad.open` / `orcad.close` / `orcad.snapshot` | `orcad open|close|snapshot` | 否（workflow only） |
| `desktop.capture` | `desktop capture` | 否（底层传输，保留给 debug） |

### 5.2 分组与命令帮助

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

### 5.3 参数绑定

| 端口类型 | CLI 形式 |
|---|---|
| `file`、`path`、`image`、`directory`、`string` | `--name <value>` |
| `number` | `--name <number>` |
| `bool` | `--name`（true）、`--no-name`（false）、`--name=false` |
| `list` | 重复 `--name <value>`，例如 `--layers TOP --layers BOTTOM` |
| `map` / JSON | `--name '<json>'`，也支持 `--param name='<json>'` |

规则：

- 端口名 camelCase 转 kebab-case，例如 `selectedProduct` → `--selected-product`。
- 只有声明了 `positional` 时，命令路径后的第一个自由 token 才绑定到该端口；同时给位置参数和对应 flag 视为用法错误。
- 必填缺失、扩展名不符、未知选项、scalar 端口重复传参都在启动进程前失败，退出码 `2`。
- `out` 省略时落到本次 run 的 `out/`：目录型为 `<run>/out`，文件型为 `<run>/out/<command>.<ext>`。这是 CLI 语法糖，不改变 capability 契约。
- 文件输入在绑定前转绝对路径，与 `ac run --input` 一致。
- 直接调用只接受 `standalone: true` 的能力；workflow-only 能力会明确拒绝并提示用 workflow。

### 5.4 执行与证据

每条业务命令会编译成一个单节点临时 workflow，走现有的 validator → planner → interpreter → CallExecutor 链路，因此 driver 链、`--mock`、verify、事件和产物与 `ac run` 一致。

```text
runs/20261129_134725_cli-router-autoroute_a88f55/
  plan.json
  events.jsonl
  ui-trace.jsonl
  session.json
  run.json
  artifacts/
```

`--plan`（别名 `--dry-run`）只解析并展示，不执行：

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

成功输出：

```text
run 20261129_134725_cli-router-autoroute_a88f55: succeeded
  capability: cadence.router.autoroute
  completion: 100  unconnected: 0  vias: 123
  artifact: runs/.../out/lesson1.rte
  artifact: runs/.../out/lesson1.sts
```

`--json` 的 `data`：

```json
{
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
```

退出码与 `run` 相同：`0` 成功、`10` verify 失败、`20` 执行失败、`30` 环境或驱动不可用。

### 5.5 通用入口

```text
ac capability run <id> [capability 参数] [--plan|--dry-run] [--mock] [--json]
```

任何 `standalone: true` 的能力都可以这样调用，包括 `hidden` 能力。参数绑定规则与动态命令相同，但不支持位置参数，必须用 `--name`。这是脚本、补全和未来 MCP 的稳定入口。

## 6. `run`：执行与证据

### 6.1 启动

```text
ac run start <workflow> [--input FILE ...] [--param k=v ...] [--out DIR] [--mock] [--explain-drivers] [--json]
ac run <workflow> ...        # start 的简写
```

- `--input` 按顺序映射到 workflow 的第一个 `file` 或 `list` 参数，同时注入 `params.input` 和 `params.INPUT`。
- `--param` 的值若看起来是 JSON（对象、数组、数字、布尔、引号字符串）则解析为 JSON，否则作为字符串。
- `--out` 指定 run 根目录；默认使用 `config.resultRoot`（相对工作区）。
- 当前 run 同步执行；`run cancel` 写入标记，供未来分离式 run 在节点边界检查。
- 成功输出 `run <id>: succeeded`、输入/成功/失败计数和产物路径；`--json` 返回 `RunSummary`。

`RunSummary` 字段：

```json
{
  "runId": "...",
  "workflowId": "...",
  "workflowUid": "...",
  "status": "succeeded",
  "startedAt": "...",
  "finishedAt": "...",
  "inputs": 1,
  "succeeded": 1,
  "failed": 0,
  "params": { },
  "artifacts": ["..."],
  "errors": []
}
```

### 6.2 查看

```text
ac run list [--json]
ac run status <run-id> [--json]
ac run events <run-id> [--follow] [--json]
ac run cancel <run-id>
ac run resume <run-id>       # 计划
```

- `list` 按 run id 从新到旧列出。
- `status` 读取 `runs/<id>/run.json`；不存在时退出 `30`。
- `events` 输出 `events.jsonl` 中的事件；`--follow` 计划支持。
- `cancel` 只写入 `cancel.requested`，不会中断当前同步 run。
- `resume` 计划支持；当前明确报错，提示用相同输入重新运行。

### 6.3 产物

```text
ac run artifacts <run-id> [--json]
ac run artifact <run-id> <name-or-path> [--json]
```

- `artifacts` 列出本次 run 记录的产物路径。
- `artifact` 对文本直接输出；二进制或超过 2 MiB 的文件返回路径、大小和 `binary` 标志。
- `ac artifact list|read` 是等价别名，计划移除。

### 6.4 PCB 验证批次

```bash
ac verify drc packs/pcb-verification/examples/board-a.acverify --mock
ac run suite pcb-verification packs/pcb-verification/examples/jobs.json --mock --json
ac run suite pcb-verification /path/to/jobs.json --out /path/to/runs
```

`ac verify <check> <case.acverify>` 直接运行一个已启用的检查。`ac run suite <id> <jobs.json>` 按文件中的案例顺序执行，板内检查顺序由 suite 定义。`--out` 指定批次记录的根目录，省略时使用工作区配置。

批次生成 `suite-result.json`，按案例和检查汇总 `pass`、`fail`、`not_evaluated`、`error`。个别检查失败时继续后续检查。批次结束后，有 `fail` 或 `error` 时退出 `20`。`not_evaluated` 表示分析完成，案例没有设定判定限值。案例格式和真实执行条件见[插件手册](../packs/pcb-verification/README.md)。

## 7. `session`：活动软件会话

会话表示已经打开、仍可操作的软件实例，包含 `id`、`app`、`state`、窗口信息和所属 run。

```text
ac session list [--run <run-id>] [--app <app>] [--active] [--json]
ac session show <id> [--json]
ac session close <id> [--force]
ac session clean [--dry-run] [--force]
ac session attach <id>       # 计划
```

- `list` 默认扫描所有 run 的 `session.json`，从新到旧；`--active` 只显示未关闭会话。
- `show`/`close` 接受完整 id 或唯一前缀；不唯一时列出候选并退出 `2`。
- `close` 优先通过 desktop driver / `ac-agent` 关闭窗口；`--force` 只把会话标记为关闭，不操作系统窗口。
- `clean` 清理进程已退出或所属 run 已过期的会话；`--dry-run` 只列出将要清理的项。
- `attach` 计划支持，用于把会话交给后续手工操作。

`session list --json` 的元素：

```json
{
  "id": "sess-a1b2c3",
  "app": "allegro",
  "state": "ready",
  "driver": "desktop",
  "updatedAt": "...",
  "runId": "...",
  "data": { "title": "...", "hwnd": "0x00123456" }
}
```

### 7.1 交互式 shell

在终端里直接运行 `ac`（或 `ac shell`）进入交互式 shell；非终端环境仍打印帮助，不会阻塞脚本。

```text
$ ac
auto-cadence 0.1.0
workspace: D:\work\cadence
type 'help' for commands, 'open <workflow>' to enter a workflow, 'exit' to leave

ac> open pcb-review
entered workflow pcb-review (type 'back' to leave)
pcb-review> run --input D:\data\a.brd --mock
run 20261129_..._pcb-review_ab12cd: succeeded
pcb-review> step add drc --call allegro.report.drc --arg input=board
pcb-review> back
ac> exit
```

进入 workflow 后，命令相对于当前 workflow，不需要重复写 id：

| 输入 | 等价命令 |
|---|---|
| `run ...` | `run start <workflow> ...` |
| `validate` / `plan` / `fmt` / `cat` / `view` / `test` / `apply` | `workflow <命令> <workflow> ...` |
| `step add ...` | `workflow step add <workflow> ...` |
| `var set ...` | `workflow var set <workflow> ...` |
| `rename <new-id>` | `workflow rename <workflow> <new-id>` |
| `delete` | 先 y/n 确认，再 `workflow delete <workflow> --force` |

shell 内置命令：`open <workflow>` / `use <workflow>` 进入上下文，`back` / `close` 返回根，`pwd`、`cd`、`clear`、`history`、`exit` / `quit`。任何完整的 `ac` 命令（`workflow list`、`run status`、`capability ...`、`doctor` 等）也可以直接输入。

交互能力：

- **Tab 补全**：命令、app 分组、workflow id、capability id、run id、文件路径和选项。
- **上下左右**：历史记录、行内移动；Home/End、Delete、Backspace。
- **Ctrl 快捷键**：`Ctrl+A/E` 行首/行尾，`Ctrl+U/K/W` 删除，`Ctrl+L` 清屏，`Ctrl+C` 取消当前行，`Ctrl+D` 退出。
- **y/n 确认**：删除 workflow、关闭会话等危险操作会询问；直接回车采用默认值。
- **历史持久化**：保存在工作区 `.ac_history`，已加入 `.gitignore`。
- **颜色**：终端下使用低饱和 ANSI 颜色；设置 `NO_COLOR` 可关闭。

## 8. `capability`：能力目录

```text
ac capability list [--app <app>] [--json]
ac capability view <id> [--json]
ac capability health [--app <app>] [--mock] [--strict] [--json]
ac capability commands [--all] [--json]
ac capability which <command|id> [--json]
ac capability run <id> [capability 参数] [--plan|--dry-run] [--mock] [--json]
ac capability lint [--strict] [--json]
```

- `list` 列出 id、名称、版本、所属 app、参数/输出数量。
- `view` 输出原始清单；`--json` 返回清单对象。
- `health` 展示每个 capability 的 driver 链和选中项；`--strict` 时任一可运行能力没有可用 driver 即退出 `10`。
- `commands` 列出已声明的业务命令；默认只列可运行命令，`--all` 包含 workflow-only 和 hidden。`--json` 元素：

```json
{
  "command": "router autoroute",
  "aliases": ["router route"],
  "capability": "cadence.router.autoroute",
  "runnable": true,
  "params": ["input", "out", "strategy"],
  "outputs": ["route", "status", "completion", "unconnected", "vias"]
}
```

- `which` 把命令路径或 capability id 解析成同一份元数据；命令路径按词分开写，例如 `ac capability which allegro gerber`。找不到退出 `2`。
- `run` 是 5.5 的通用入口。
- `lint` 检查命令与别名冲突、保留名、`standalone` 缺少 `command`、`positional` 指向无效端口等；有 error 退出 `10`，`--strict` 时 warning 也失败。

## 9. `app`：软件档案

```text
ac app list [--json]
ac app view <id> [--json]
ac app probe <id> [--json]
ac app locators <id> [--json]
```

- `list` 列出 app id、名称、进程和版本。
- `view` 输出原始 `app.json`。
- `probe` 只读探测每个 driver 对该 app 的可用性。
- `locators` 列出该 app 的 locator：id、screen、strategy、confidence、lastVerified。用于维护窗口/菜单匹配规则。

## 10. `config`：工作区设置

```text
ac config list [--json]
ac config get <key> [--json]
ac config set <key> <value> [--json]
ac config unset <key> [--json]
```

配置键：

| 键 | 类型 | 默认 | 说明 |
|---|---|---|---|
| `resultRoot` | string | `runs` | run 根目录，相对工作区或绝对路径 |
| `resultPathMode` | string | `relative` | 预留：产物路径记录方式 |
| `defaultTimeoutMs` | number | `180000` | capability 和 wait 的默认超时 |
| `mock` | bool | `false` | 默认是否使用 mock |

- `set` 校验类型和取值；未知键退出 `2`。
- `unset` 恢复默认值。

## 11. `doctor`：环境诊断

```text
ac doctor [--verbose] [--json]
```

检查项：工作区存在且可读、`config.json` 可解析、schema 存在、capability/app/locator 数量、命令冲突、driver 可用性、`ac-agent` 路径、`CADENCE_ROOT` 与关键可执行文件、`runs/` 可写。

人类可读输出：

```text
auto-cadence 0.1.0  [windows]
home: D:\work\cadence
ok   workspace
ok   config
ok   schemas
ok   capabilities     15
ok   apps             3
ok   commands         8 runnable, 0 conflicts
ok   drivers          desktop, cli, mock
fail agent            ac-agent.exe not found (set AC_AGENT)
capabilities: 15  apps: 3  workflows: 7
```

任一检查失败时退出 `30`；`--json` 返回完整报告。`--verbose` 增加 driver 明细和路径。

## 12. 其他命令

### 12.1 `completion`

```text
ac completion bash|zsh|fish|powershell
```

向 stdout 输出补全脚本。补全脚本会调用隐藏命令 `ac __complete <words...>` 获取动态命令，因此新增能力包后补全自动更新。

```bash
# bash
source <(ac completion bash)

# zsh
source <(ac completion zsh)

# fish
ac completion fish | source

# PowerShell
ac completion powershell | Out-String | Invoke-Expression
```

### 12.2 `debug`

```text
ac debug probe
ac debug windows [--filter <regex>]
ac debug uia <hwnd> [--type MenuItem] [--max 900]
ac debug screenshot <hwnd> <out.png>
ac debug agent <agent-command> [--arg k=v ...]
```

仅用于诊断，不出现在 workflow 语法中，默认不显示在主帮助里。需要 `ac-agent.exe`。

### 12.3 `mcp`

```text
ac mcp serve [--stdio] [--http <addr>]      # 计划
```

预留给 MCP server；实现时复用 Application 服务，不 shell out 到 CLI。

## 13. 交互细则

### 13.1 错误消息

用法错误统一以 `usage:` 开头，并给出一条可执行建议：

```text
usage: unknown option '--fromat'
run 'ac workflow fmt --help' for usage
```

```text
usage: missing required option --input (file, .dsn)
run 'ac router autoroute --help' for usage
```

```text
usage: --input expects .dsn, got .brd
```

workflow-only 能力：

```text
usage: 'allegro open' requires a live GUI session and is workflow-only
use: ac workflow cat allegro-open-close
```

`--json` 时上述错误只输出 JSON envelope，不再输出人类可读文本。

### 13.2 保留名与冲突

capability 命令不得占用以下首段：

```text
file  workflow  wf  run  exec  session  capability  cap  app
config  doctor  init  completion  debug  help  version  mcp  artifact  shell
```

同一命令路径或别名被两个 capability 声明时，两个都不注册；`doctor` 和 `capability lint` 报 `E-CLI-001`。命令段只允许小写字母、数字和连字符，深度 2–3。

### 13.3 环境变量

| 变量 | 用途 |
|---|---|
| `AC_HOME` | 工作区根目录；优先级低于 `--home` |
| `CADENCE_ROOT` | Cadence 安装根目录，用于展开 `app.json` 中的可执行文件路径 |
| `AC_AGENT` | `ac-agent.exe` 路径；未设置时按 `CADENCE_AGENT_PATH`、可执行文件目录、`bin/`、当前目录查找 |
| `AC_MOCK_FAIL` | mock 失败注入；`*` 或具体 capability id |
| `NO_COLOR` | 设置后关闭 ANSI 颜色 |
| `AC_PACK_ROOT` | `ac init` 复制内置能力包的源目录 |

### 13.4 路径与工作区

- 工作区按 `--home` → `AC_HOME` → 当前目录向上查找的顺序确定。
- `runs/` 默认位于工作区下；`--out` 可覆盖单次 run 的根目录。
- 输入文件在进入执行前转绝对路径；`resultPathMode` 为预留项，当前不影响产物路径记录。
- 工作区不可写时，`doctor` 失败，`run` 退出 `30`。

## 14. 常用组合

```bash
# 选择输入并执行
ac file add testdata
ac file view
ac exec pcb-review --mock

# 编排与静态检查
ac workflow list
ac workflow cat pcb-review
ac workflow fmt --check pcb-review
ac workflow validate --strict pcb-review
ac workflow plan router-autoroute --input testdata/lesson1.dsn --explain-drivers

# 无 Cadence 的完整回归
ac run start pcb-manufacturing --input testdata/board_a.brd --input testdata/board_b.brd --mock
ac run start pcb-review --input testdata/board_a.brd --mock --json

# 直接跑无状态能力
ac router autoroute testdata/lesson1.dsn --mock
ac router autoroute testdata/lesson1.dsn --strategy strategies/router-autoroute.json
ac allegro gerber testdata/board_a.brd --out runs/gerber --mock
ac capability run cadence.router.autoroute --input testdata/lesson1.dsn --mock

# 查执行证据
ac run list
ac run status <run-id>
ac run events <run-id>
ac run artifacts <run-id>
ac run artifact <run-id> <path-from-artifacts>

# 环境与目录
ac capability commands --json
ac capability health --strict
ac app probe allegro
ac doctor --json
ac completion bash

# 交互式工作
ac
ac shell
# ac> open pcb-review
# pcb-review> run --input testdata/board_a.brd --mock
# pcb-review> back
```
