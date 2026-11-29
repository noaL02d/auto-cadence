# Workflow 位置变量与插件端口

Workflow 的 `locations` 定义命名路径，Plugin manifest 定义输入输出端口，步骤通过
`bindings` 把位置变量传给端口。

```json
{
  "locations": {
    "OUTPUT": "${RUN_DIR}/router",
    "ROUTED_RTE": "${OUTPUT}/final.rte"
  },
  "steps": [
    {
      "id": "autoroute",
      "name": "Autoroute",
      "kind": "plugin",
      "plugin": "cadence.router",
      "config": "router-autoroute",
      "bindings": {
        "INPUT": "INPUT",
        "OUTPUT": "OUTPUT"
      }
    }
  ]
}
```

## 系统变量

| 变量 | 含义 |
|---|---|
| `INPUT` | 文件选择器中的当前输入文件，完整绝对路径，只读 |
| `RUN_DIR` | 当前文件的隔离运行目录，完整绝对路径 |
| `RUN_ID` | 当前运行 ID |
| `WORKFLOW_DIR` | workflow 文件所在目录 |

批量选择多个文件时，每个文件分别执行一次 workflow，每轮 `INPUT` 指向当前文件。

## 表达式

位置变量可以引用其他位置变量，声明顺序无关：

```json
{
  "BOARD_DIR": "${parent(INPUT)}",
  "OUTPUT": "${BOARD_DIR}/output/${stem(INPUT)}",
  "ROUTER_WORK": "${OUTPUT}/routing"
}
```

支持：

```text
${NAME}
${parent(NAME)}
${filename(NAME)}
${stem(NAME)}
${join(NAME, 'literal', ...)}
```

所有位置变量展开后必须是绝对路径，并自动经过规范化。`"./output"` 和 `"../output"` 不能作为
完整位置值；应从 `INPUT`、`RUN_DIR` 或其他绝对位置派生。

运行时可以临时覆盖位置变量，不修改 workflow 文件：

```powershell
cadence-auto exec board-flow `
  --location 'OUTPUT=D:\results\${RUN_ID}\router'
```

`INPUT`、`RUN_DIR`、`RUN_ID`、`WORKFLOW_DIR` 是保留变量，不能被覆盖。

## Plugin 端口

Plugin manifest 声明端口类型：

```json
{
  "id": "cadence.router",
  "runner": "router",
  "configKind": "router",
  "inputs": {
    "INPUT": {
      "kind": "file",
      "format": "specctra-dsn",
      "extensions": [".dsn"],
      "required": true
    }
  },
  "outputs": {
    "OUTPUT": {
      "kind": "directory",
      "required": true
    }
  }
}
```

检查文件类型时使用 Plugin 声明的扩展名。扩展名不匹配只产生 Warning，不代表文件内容一定不兼容；
最终仍由 Plugin 在执行时验证。

## Warning 与 Error

| 显示 | 含义 | 默认行为 |
|---|---|---|
| `W V001` | 位置变量未定义 | 阻止，可忽略 |
| `E V001` | 变量依赖循环 | 始终阻止 |
| `W F001` | 文件后缀与 Plugin 输入类型不匹配 | 阻止，可忽略 |
| `W V002` | 必需输入目录不存在 | 阻止，可忽略 |
| `W P001` | Plugin 必需端口未绑定 | 阻止，可忽略 |
| `W F002` | 文件与目录类型不匹配 | 阻止，可忽略 |
| `E V002` | 目录无法创建 | 始终阻止 |
| `E V003` | 位置变量名称重复或使用保留名 | 始终阻止 |
| `E V004` | 表达式无法解析或结果不是绝对路径 | 始终阻止 |

忽略 Warning：

```powershell
cadence-auto exec board-flow --ignore-warning F001
cadence-auto config set ignoreWarnings F001,V001
cadence-auto workflow ignore-warning board-flow F001
```

Error 不能被忽略。

`--ignore-warning` 只影响当前调用；`config ignoreWarnings` 影响当前 CLI 工作区；workflow
自己的 `validation.ignoreWarnings` 随 workflow 保存。

## 查看

```powershell
cadence-auto workflow view board-flow
cadence-auto workflow view board-flow warnings
cadence-auto workflow warnings board-flow
cadence-auto plugin view cadence.router
```

`workflow view` 同时显示声明表达式、解析后的绝对路径、Plugin 端口绑定和全部校验问题。
实际运行时，`run.json` 的每个文件结果还会记录 `resolvedLocations` 和
`resolvedBindings`，便于复盘本轮到底使用了哪些路径。
