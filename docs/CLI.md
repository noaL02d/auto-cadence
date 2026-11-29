# CLI

单可执行文件 `ac`（Windows 为 `ac.exe`）。所有命令支持 `--json`，返回统一 envelope：

```json
{ "ok": true, "data": { } }
{ "ok": false, "exitCode": 20, "error": { "category": "runtime", "code": "R300", "message": "..." } }
```

全局选项：

| 选项 | 说明 |
|---|---|
| `--home <dir>` | 工作区根目录；默认 `AC_HOME`、当前目录或上级目录 |
| `--json` | 机器可读输出 |
| `--verbose` | 预留详细输出 |
| `-h, --help` | 帮助 |
| `-V, --version` | 版本 |

退出码：`0` 成功、`2` 用法错误、`10` 校验/断言失败、`20` 运行失败、`30` 环境不可用。

## Workflow

```text
ac workflow list
ac workflow cat <id>                  # 输出 DSL
ac workflow view <id>                 # DSL + 校验 + 路径（--json 为对象）
ac workflow create <id> [--name <name>]
ac workflow rename <id> <new-id> [--name <name>]
ac workflow delete <id> --force
ac workflow fmt <id> [--check]
ac workflow apply <id> [file|-]
ac workflow validate <id> [--mock] [--strict]
ac workflow plan <id> [--input FILE ...] [--param k=v ...] [--mock] [--explain-drivers]
ac workflow test <id> [--input FILE ...] [--param k=v ...]
```

- `fmt --check` 在投影不是最新时返回 `10`。
- `apply` 从 stdin 读取时使用 `-` 或省略文件名；自动识别 JSON（首字符 `{`）或 DSL。
- `plan` 不执行副作用；driver 探测只读。`--explain-drivers` 打印完整候选链。
- `test` 始终使用 mock，输出写入 `.test-runs/`。

### Step 编辑

```text
ac workflow step add <id> <step-id> --call <capability> [--arg name=value ...] [--as session] [--after step-id]
ac workflow step modify <id> <step-id> [--timeout 300s] [--note text] [--disable|--enable] [--as session] [--call cap] [--arg name=value ...]
ac workflow step move <id> <step-id> (--before|--after) <step-id>
ac workflow step delete <id> <step-id>
ac workflow step enable|disable <id> <step-id>
```

`--arg` 的值默认是字符串；以下形式按表达式解析：以引号/数字/`[`/`(` 开头、`true/false/null`、包含 `(`。也可以显式写 `--arg 'out=expr:join(out, "drc.txt")'`。

### 变量

```text
ac workflow var set <id> <NAME> <expression>
ac workflow var delete <id> <NAME>
ac workflow var list <id>
```

### 迁移

```text
ac workflow migrate ...
```

v2 只支持新模型；旧 `profile.json` 不兼容，命令会明确报错。

## Run

```text
ac run start <workflow> [--input FILE ...] [--param k=v ...] [--out DIR] [--mock] [--explain-drivers]
ac run <workflow> ...                  # start 的别名
ac run status <run-id>
ac run events <run-id>
ac run list
ac run cancel <run-id>
```

- `--input` 会按顺序映射到 workflow 的第一个 `file` 或 `list` 参数；同时注入 `params.input` 和 `params.INPUT`。
- `--param` 的值若看起来是 JSON（对象/数组/数字/布尔/引号字符串）则解析为 JSON，否则作为字符串。
- `--out` 指定 run 根目录；默认 `config.resultRoot`（相对工作区）。
- 当前 run 是同步执行；`run cancel` 写入 `cancel.requested`，供未来的分离式 run 在节点边界检查。
- `run status`/`events` 读取 `runs/<run-id>/` 下持久化文件，可在另一个进程调用。

## Catalog

```text
ac capability list
ac capability view <id>
ac capability health [--mock]

ac app list
ac app view <id>
ac app probe <id>

ac session list
ac artifact list <run-id>
ac artifact read <run-id> <name-or-path>
```

- `capability health` 展示每个 capability 的 driver 链与选中项。
- `app probe` 展示各 driver 对该 app 的只读探测结果。
- `session list` 展示最近一次 run 的 `session.json`。
- `artifact read` 对文本直接输出；二进制/超大文件返回路径与大小。

## 环境与配置

```text
ac doctor
ac config list
ac config get <key>
ac config set <key> <value>
```

配置键：

| 键 | 默认 | 说明 |
|---|---|---|
| `resultRoot` | `runs` | run 根目录（相对或绝对） |
| `resultPathMode` | `relative` | 预留 |
| `defaultTimeoutMs` | `180000` | capability/等待默认超时 |
| `mock` | `false` | 默认是否 mock |

`doctor` 检查工作区、manifest 加载、capability/app 数量、driver 可用性，并输出版本与平台。

## 调试

```text
ac debug probe
ac debug windows [--filter <regex>]
ac debug uia <hwnd> [--type MenuItem] [--max 900]
ac debug screenshot <hwnd> <out.png>
ac debug agent <agent-command> [--arg k=v ...]
```

调试命令只用于诊断，不出现在 workflow 语法中；需要 `ac-agent.exe`。

## 示例

```bash
# 无 Cadence 的完整回归
ac run start pcb-manufacturing --input testdata/board_a.brd --input testdata/board_b.brd --mock

# 看 driver 链
ac workflow plan router-autoroute --input testdata/lesson1.dsn --explain-drivers

# CI 风格
ac workflow fmt --check pcb-review
ac workflow validate --strict pcb-review
ac run start pcb-review --input a.brd --json | jq '.data.status'
```
