# Cadence Autopilot 架构

## 1. 定位

Cadence Autopilot 是一个无自带图形前端的 CLI 自动化平台。它负责：

- 管理 Workflow、位置变量、Router 配置和 Plugin 端口。
- 在每个输入文件的隔离运行目录中执行步骤。
- 通过 CLI、MaaFramework、Win32/UIA 驱动 Cadence 产品。
- 记录结构化结果、校验问题、事件和产物，支持复现。

“GUI 自动化”仍然是平台能力，但指的是控制 Cadence 产品自身的窗口，不是本项目提供桌面 GUI。

## 2. 系统分层

```mermaid
flowchart TB
    User["用户 / CI / AI Agent"]
    CLI["CadenceAuto.Cli<br/>batch · interactive · workflow session"]

    subgraph Core["CadenceAuto.Core"]
        Runtime["CadenceAutoRuntime"]
        Stores["ProfileStore / RouterStore / PluginStore"]
        Validator["ProfileValidator<br/>WorkflowValidator"]
        Resolver["WorkflowLocationResolver"]
        Run["RunService"]
        Steps["StepRunner"]
        RouterRun["RouterRunner"]
        Error["ErrorPolicyEngine"]
        Result["RunResult / Artifacts / Events"]
    end

    subgraph Native["Native automation"]
        Maa["MaaFramework C++ runtime"]
        Agent["CadenceAgent.exe<br/>Win32 · UIA · capture · input"]
    end

    subgraph Cadence["Cadence products"]
        Capture["Capture / Capture CIS"]
        Editor["Allegro PCB Editor"]
        Router["Allegro PCB Router / SPECCTRA"]
        Analysis["Sigrity / APD / SiP"]
    end

    subgraph Data["Persistent data"]
        Workflows["profiles/&lt;id&gt;/profile.json"]
        Routers["routers/&lt;id&gt;/router.json"]
        Plugins["plugins/&lt;id&gt;/plugin.json"]
        Schemas["schemas/*.json"]
        Resources["resources/ templates / OCR / menus"]
        Outputs["run.json · events.jsonl · artifacts"]
    end

    User --> CLI
    CLI --> Runtime
    Runtime --> Stores
    Runtime --> Validator
    Validator --> Resolver
    Runtime --> Run
    Run --> Steps
    Run --> RouterRun
    Steps --> Error
    Run --> Result
    Steps --> Maa
    Steps --> Agent
    RouterRun --> Agent
    Maa --> Capture
    Agent --> Editor
    Agent --> Router
    Agent --> Analysis
    Stores --> Workflows
    Stores --> Routers
    Stores --> Plugins
    Validator --> Schemas
    Steps --> Resources
    Result --> Outputs
```

## 3. 核心组件

| 组件 | 职责 |
|---|---|
| `CadenceAuto.Cli` | 唯一前端；批处理、交互模式、Workflow 会话和 Cadence GUI 自动化命令 |
| `CadenceAutoRuntime` | 组装 Store、Validator、Runner、Native 和 GUI 自动化服务 |
| `ProfileStore` | 读写 Workflow，支持可读 ID、隐藏 UID 和重命名 |
| `RouterStore` | 读写独立 Router 配置，支持隐藏 UID 和重命名 |
| `PluginStore` | 读取 Plugin manifest 与输入/输出端口 |
| `WorkflowLocationResolver` | 解析位置变量依赖，生成规范化绝对路径 |
| `WorkflowValidator` | 检查变量、文件类型、目录和 Plugin 端口 |
| `RunService` | 执行队列、文件隔离、步骤顺序、错误策略和运行结果 |
| `StepRunner` | 执行 CLI、native、Maa 和 check 步骤 |
| `RouterRunner` | 编译 Router `.do`，启动 SPECCTRA，解析 `.did/.sts` |
| `CadenceAgent.exe` | Cadence 产品窗口发现、截图、UIA、输入和产品选择 |
| MaaFramework | 模板、OCR、特征匹配、Pipeline 和回调 |

## 4. 数据模型

```mermaid
classDiagram
    class ProfilePackage {
        +string uid
        +string id
        +string name
        +Dictionary locations
        +WorkflowValidationSettings validation
        +List~ProfileStep~ steps
    }

    class ProfileStep {
        +string id
        +string kind
        +string plugin
        +string config
        +string configUid
        +Dictionary bindings
    }

    class RouterDefinition {
        +string uid
        +string id
        +string name
        +string productChoice
        +string unit
        +List~RouterStage~ stages
    }

    class PluginDefinition {
        +string id
        +string runner
        +string configKind
        +Dictionary inputs
        +Dictionary outputs
    }

    class RunResult {
        +string runId
        +string profileUid
        +RunStatus status
        +List~FileRunResult~ files
    }

    ProfilePackage "1" o-- "*" ProfileStep
    ProfileStep --> PluginDefinition : plugin
    ProfileStep --> RouterDefinition : configUid
    ProfilePackage "1" --> "*" RunResult : executes
```

`uid` 是稳定的隐藏身份；可读 `id` 和 `name` 可以修改。Workflow 引用 Router 时，以
`configUid` 为权威，`config` 只用于显示和旧数据兼容。

## 5. Workflow 与位置变量

Workflow 包含有序步骤和命名位置变量：

```json
{
  "uid": "stable-workflow-uid",
  "id": "board-flow",
  "locations": {
    "OUTPUT": "${RUN_DIR}/router",
    "ROUTED_RTE": "${OUTPUT}/final.rte"
  },
  "steps": [
    {
      "id": "autoroute",
      "kind": "plugin",
      "plugin": "cadence.router",
      "config": "router-autoroute",
      "configUid": "stable-router-uid",
      "bindings": {
        "INPUT": "INPUT",
        "OUTPUT": "OUTPUT"
      }
    }
  ]
}
```

系统变量：

| 变量 | 含义 |
|---|---|
| `INPUT` | 当前输入文件，只读绝对路径 |
| `RUN_DIR` | 当前文件隔离运行目录 |
| `RUN_ID` | 当前运行 ID |
| `WORKFLOW_DIR` | Workflow 文件目录 |

允许变量依赖，禁止循环。所有最终位置必须是绝对路径，并在运行时规范化。

## 6. Plugin 端口绑定

```mermaid
flowchart LR
    INPUT["Workflow<br/>INPUT"]
    OUTPUT["Workflow<br/>OUTPUT"]

    subgraph RouterPlugin["cadence.router"]
        RIN["input port<br/>INPUT · .dsn"]
        ROUT["output port<br/>OUTPUT · directory"]
        CONFIG["Router config<br/>router-autoroute"]
        ENGINE["RouterCompiler<br/>RouterRunner"]
    end

    INPUT -->|binding| RIN
    OUTPUT -->|binding| ROUT
    CONFIG --> ENGINE
    RIN --> ENGINE
    ENGINE --> ROUT
    ROUT --> ART["final.rte<br/>final.sts<br/>best.wir<br/>router-result.json"]
```

Plugin 只接收绑定到自身端口的绝对路径，不接收整个 Workflow 路径表。Router 是可复用的 Plugin
配置，不是与 Workflow 平级的执行对象。

## 7. 执行时序

```mermaid
sequenceDiagram
    actor User
    participant CLI as CadenceAuto.Cli
    participant Store as Stores
    participant Validator as WorkflowValidator
    participant Run as RunService
    participant Plugin as Plugin runtime
    participant Agent as CadenceAgent / Maa
    participant Cadence as Cadence product

    User->>CLI: workflow open / exec
    CLI->>Store: load workflow + router + plugin
    Store-->>CLI: definitions
    CLI->>Validator: resolve locations + validate bindings
    Validator-->>CLI: paths + warnings/errors
    alt errors or unignored warnings
        CLI-->>User: block with W/E codes
    else valid or warning ignored
        CLI->>Run: execute inputs
        loop each input file
            Run->>Run: create isolated run directory
            Run->>Plugin: execute ordered steps
            Plugin->>Agent: CLI/native/Maa request
            Agent->>Cadence: UIA / capture / input
            Cadence-->>Agent: window / files / status
            Agent-->>Plugin: structured result
            Plugin-->>Run: artifacts + metrics
        end
        Run-->>CLI: run.json / events.jsonl / state.json
        CLI-->>User: status + output directory
    end
```

## 8. Workflow 会话

```text
cadence-auto workflow open [id|uid]
workflow(board-flow)> view warnings
workflow(board-flow)> location set OUTPUT '${RUN_DIR}/router'
workflow(board-flow)> attach router-autoroute --step autoroute
workflow(board-flow)> exec
workflow(board-flow)> deactivate
```

会话使用 Workflow 的隐藏 UID 保持上下文。工作流重命名后，当前会话和后续 `exec` 仍指向同一个
Workflow。

## 9. 校验与错误策略

Warning 默认阻止执行，可以按编号忽略；Error 永远阻止执行。

| 编号 | 含义 |
|---|---|
| `W V001` | 位置变量未定义 |
| `E V001` | 变量依赖循环 |
| `W F001` | 文件后缀与 Plugin 输入类型不匹配 |
| `W V002` | 必需输入目录不存在 |
| `W P001` | Plugin 必需端口未绑定 |
| `W F002` | 文件与目录类型不匹配 |
| `E V002` | 目录无法创建 |
| `E V003` | 位置变量名重复或使用保留名 |
| `E V004` | 表达式无法解析或不是绝对路径 |

执行中的步骤失败进入 `ErrorPolicyEngine`，可执行重试、跳过、继续、恢复、暂停或中止。

## 10. 持久化目录

```text
autopilot/
  profiles/<id>/profile.json     Workflow
  routers/<id>/router.json       Router 参数
  plugins/<id>/plugin.json       Plugin 端口契约
  schemas/                       JSON Schema
  resources/                     OCR、模板、菜单等运行资源
  evidence/                      实测证据
  testdata/                      回归输入与历史测试数据
  docs/                          架构和 CLI 文档
  src/CadenceAuto.Core/          Core
  src/CadenceAuto.Cli/           CLI
  tests/CadenceAuto.Core.Tests/  xUnit
  native/CadenceAgent/           Win32/UIA Agent
```

运行结果写入用户通过 `--out` 或 config 指定的位置，不写入源码目录。

## 11. 安全边界

- 输入在独立运行目录中处理。
- 不修改 license、不绕过授权。
- Warning 必须显式忽略；Error 不可忽略。
- 不使用固定屏幕绝对坐标，窗口状态变化后重新读取 UIA/截图。
- 所有设计修改和自动化测试使用副本。
- 许可不可用或未知错误默认暂停，不把“窗口打开”当作“功能完成”。

## 12. 扩展点

新增工具时优先实现 Plugin manifest 和 runner：

1. 声明 `inputs` / `outputs` 端口及格式。
2. 在 Workflow 中绑定位置变量。
3. 通过 `exec` 执行或通过 `workflow open` 会话调试。
4. 用 Warning/Error 编号表达可恢复问题和阻塞问题。
5. 将执行结果写入标准 `StepRunResult` / `RunResult`。

第二阶段 MCP 应直接调用同一 Core，不复制校验、队列和错误策略。
