# Workflow DSL 与 AST

`workflows/<id>/workflow.json` 是权威 AST；`workflow.cflow` 是同一棵树的文本投影。CLI 的 `workflow fmt` 重新生成投影，`workflow apply` 从 DSL 或 JSON 写回 AST。

## 1. 文件布局

```text
workflows/pcb-review/
  workflow.json      # canonical AST
  workflow.cflow     # generated DSL projection
```

AST 顶层：

```json
{
  "schemaVersion": "2.0",
  "uid": "稳定 id，重命名不变",
  "id": "pcb-review",
  "name": "PCB review",
  "version": "2.0.0",
  "params": { "boards": { "type": "file", "extensions": [".brd"], "required": true } },
  "vars": { "OUT_ROOT": { "t": "call", "...": "..." } },
  "defaults": { "timeoutMs": 300000, "onError": "stop" },
  "body": [ { "kind": "foreach", "...": "..." } ]
}
```

## 2. 语法

```text
workflow      := "workflow" name "(" header? ")" "{" decl* "}"
header        := ("version" ":" number | "name" ":" string) ("," ...)*
decl          := params | vars | defaults | stmt

params        := "params" "{" param* "}"
param         := ident ":" type ("[" ext ("," ext)* "]")? "required"? ("=" expr)?
vars          := "vars" "{" (ident (":" | "=") expr)* "}"
defaults      := "defaults" "{" ("timeout" ":" duration | "on_error" ":" ident)* "}"

stmt          := ("disable")? ("[" ident "]")? core
core          := call | let | if | foreach | try | wait | assert | fail | emit
call          := "call" capability "(" args? ")" ("as" ident)?
let           := "let" ident "=" expr
if            := "if" expr block ("else" block)?
foreach       := "foreach" ident "in" expr block
try           := "try" block "on" "error" ident block
wait          := "wait" expr ("timeout" duration)?
assert        := "assert" expr ("," string)?
fail          := "fail" expr
emit          := "emit" expr
block         := "{" stmt* "}"
args          := arg ("," arg)*
arg           := (ident ":")? expr
```

- 语句以换行或 `;` 结束；括号/方括号内允许换行。
- 注释 `# ...`；语法上附着到下一个节点的 `note` 字段。
- 标识符可以包含 `-`（workflow id、节点 id），capability 使用 `.` 分段。
- 字符串支持双引号和单引号，转义 `\n \r \t \" \' \\`。
- 时长：`500ms`、`2s`、`5m`、`1h`；AST 统一存毫秒，formatter 归一化输出。
- 节点 id 用 `[open]` 前缀；不写 id 也可以执行，但 CLI 编辑不稳定，validator 给出 `W020`。
- `disable [id] call ...` 保留但跳过该节点。

## 3. 节点语义

| 节点 | 语义 |
|---|---|
| `call cap(args) as x` | 解析 capability、补默认参数、检查 `requires`、选 driver、执行、`verify`、把 `outputs` 绑定到 `x`（有 `session` 输出时绑定 session） |
| `let x = expr` | 求值并写入当前作用域 |
| `if cond { } else { }` | 真值判断；分支使用子作用域 |
| `foreach x in list { }` | 遍历列表/glob；每次迭代创建子作用域，并额外提供 `INDEX` |
| `try { } on error e { }` | 捕获 `AcError`，绑定 `{category,code,message,driver,locator}` 到 `e` |
| `wait expr timeout 90s` | 轮询表达式直到为真；超时抛 `W100` |
| `assert expr, "msg"` | 假值抛 `A001` |
| `fail expr` | 主动失败，抛 `W001` |
| `emit expr` | 写 `events.jsonl`，不改变控制流 |

`call` 的位置参数按 capability `params` 的声明顺序绑定；命名参数优先。示例：

```text
call orcad.open(board) as app                  # boards -> 第一个参数 input
call orcad.open(input: board) as app           # 显式命名
```

## 4. 表达式

优先级从低到高：

```text
??  <  or  <  and  <  == != > >= < <=  <  + -  <  * /  <  一元 not ! -  <  字段/调用
```

- 字面量：字符串、数字、布尔、`null`、列表 `[a, b]`。
- 变量：参数、`let`、`foreach`、`as` 绑定、系统变量。
- 字段：`e.code`、`app.state`、`routed.completion`。
- 调用：`join(...)`、`app.ready(timeout: 90s)`。
- 短路：`and` / `or` / `??` 按需求值。

白名单函数：

| 函数 | 说明 |
|---|---|
| `join(a, b, ...)` | 拼接路径 |
| `parent/dirname(p)` | 父目录 |
| `filename/basename(p)` | 文件名 |
| `stem(p)` | 去扩展名 |
| `absolute(p)` | 绝对化 |
| `exists(p)` / `file_exists(p)` | 路径存在 |
| `file_size(p)` | 字节数 |
| `glob(pattern)` | 单层通配，返回排序后的路径列表 |
| `env(name)` | 环境变量 |
| `len(x)` | 字符串/列表长度 |
| `lower/upper/replace` | 字符串处理 |
| `json(x)` | 紧凑 JSON 文本 |
| `contains/starts_with/ends_with` | 字符串判断 |

系统变量：`RUN_DIR`、`RUN_ID`、`WORKFLOW_DIR`、`ARTIFACTS_DIR`、`INPUT`、`MOCK`。

`INPUT` 是只读变量：Core 对 file view 中每个选中文件执行一次 workflow body，每次把 `INPUT` 绑定到当前文件。`let INPUT`、`foreach INPUT in ...`、`vars { INPUT: ... }` 都会被拒绝（校验 `V013` / 运行时 `R203`）。声明了 `file` 参数的 workflow 仍可用 `foreach board in boards`，此时每次执行只会看到当前文件。

路径约定：最终用于文件/目录的路径必须是绝对路径；`join(RUN_DIR, ...)` 是标准写法。

## 5. 参数与变量

```text
params {
  boards: file[.brd] required
  strategy: string = "router-autoroute"
}
vars {
  OUT_ROOT: join(RUN_DIR, "out")
}
```

- 参数类型：`string`、`number`、`bool`、`path`、`file`、`directory`、`list`、`map`、`session`。
- `file[.brd]` 的扩展名列表会参与输入校验与文档展示。
- `required` 参数缺失时，运行前报 `V302`。
- `vars` 按声明顺序求值，可以引用先前的变量和参数。

## 6. 校验

`ac workflow validate <id>` 返回诊断列表：

| 代码 | 含义 |
|---|---|
| `V201` | 未定义变量 |
| `V013` | 给只读系统变量 `INPUT` 赋值 |
| `V211` | 未知函数 |
| `V020` | 重复节点 id |
| `V301` | capability 不存在 |
| `V302` | 缺少必填参数 |
| `W303` | 参数字面量类型不匹配 |
| `W304` | 参数未被 capability 声明 |
| `W401` | driver 不可用/降级 |
| `W020` | 可编辑节点没有 id |
| `W501` | 路径参数是相对路径 |

Error 阻止运行；warning 默认只提示，`validate --strict` 会把 warning 也视为失败。

## 7. CLI 编辑

```bash
ac workflow create pcb-review --name "PCB review"
ac workflow apply pcb-review flow.cflow
ac workflow step add pcb-review drc --call allegro.report.drc \
    --arg input=board --arg 'out=join(out, "drc.txt")' --after ready
ac workflow step modify pcb-review drc --timeout 300s
ac workflow step move pcb-review drc --before close
ac workflow step disable pcb-review snapshot
ac workflow var set pcb-review OUT_ROOT 'join(RUN_DIR, "out")'
ac workflow fmt pcb-review
ac workflow fmt pcb-review --check
```

编辑约定：

1. 按节点 id 定位，`--after/--before` 也引用 id。
2. 修改后立即校验，失败不落盘。
3. 输出 unified diff。
4. `uid` 保持不变；只有 `workflow create` 生成新 uid。
5. `workflow plan` 在真正执行前展示 driver 链和预期产物。

## 8. 示例

```text
workflow router-autoroute(version: 2, name: "Router autoroute") {
  params { designs: file[.dsn] required }
  vars { OUT_ROOT: join(RUN_DIR, "router") }
  defaults { timeout: 900s; on_error: stop }

  foreach design in designs {
    let out = join(OUT_ROOT, stem(design))
    [route] call cadence.router.autoroute(input: design, out: out) as routed
    assert routed.completion >= 99.9, "routing did not complete"
    assert routed.unconnected == 0, "unconnected nets remain"
  }
}
```

`formatter` 是幂等的；仓库中的内置 workflow 均通过 `ac workflow fmt --check`。

### PCB 验证步骤

安装 [PCB 验证插件](../packs/pcb-verification/README.md) 后，workflow 可以直接复用 `cadence.verify.*`。检查返回业务判定，workflow 可以用 `assert` 把指定结果设为继续执行的条件。

```text
workflow verify-board(version: 2) {
  params {
    input: file[.acverify] required
  }
  [drc] call cadence.verify.drc(input: input) as drc
  assert drc.verdict == "pass", "DRC acceptance failed"
}
```

用 `ac workflow create verify-board` 和 `ac workflow apply verify-board verify-board.cflow` 注册后，可执行以下命令。

```bash
ac run start verify-board --input packs/pcb-verification/examples/board-a.acverify --mock
```

只需依次跑一组预定义检查并汇总多板结果时，可使用 `ac run suite pcb-verification jobs.json`。
