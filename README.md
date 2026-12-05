# auto-cadence

`auto-cadence` 把 Cadence 的布线、版图检查、制造输出和电路仿真编排成可重复执行的命令与工作流。每次运行都会生成结果和执行证据，便于比较不同板次。C++20 核心支持在 Linux 上运行 mock，Windows 上可通过 `ac-agent.exe` 操作 Cadence GUI。

> 本仓库只支持 v2 模型（workflow AST + capability + app/locator + driver）。旧的 `profile.json`、`kind: native/maa` 不再兼容。

## 设计目标

- **Workflow 只写业务意图**：`call allegro.open(input: board)`，不出现 exe、窗口标题、控件名、坐标或 MAA 节点。
- **Capability 是扩展点**：带类型契约、driver 优先级、前置/后置条件和证据要求；新增功能不改解释器。
- **Driver 是传输阶梯**：控制台 → UIA → 键盘 → 视觉 → 批处理 CLI → mock，逐级回退并留痕。
- **AST 是唯一真相**：`workflow.json` 落盘，`workflow.cflow` 是 DSL 投影；CLI 按节点 id 修改并输出 diff。
- **可回放**：每次 run 产出 `plan.json`、`events.jsonl`、`ui-trace.jsonl`、`session.json`、`run.json` 和产物。
- **轻量**：单可执行文件；JSON、DSL、表达式、解释器全部内置；Windows 代理单独构建。

## 构建

Windows（Visual Studio 2026 Build Tools / MSVC）：

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64
ctest --preset windows-x64
```

产物在 `build/windows-x64/bin/`（Visual Studio 多配置生成器下为 `bin/Release/`）：`ac.exe`、`ac-agent.exe`、`ac_tests.exe`。也可以直接在仓库根目录运行 `ac.cmd`（自动查找上述可执行文件）。

Windows（MinGW-w64 / GCC）：

```powershell
cmake --preset windows-mingw
cmake --build --preset windows-mingw
ctest --preset windows-mingw
```

产物在 `build/windows-mingw/bin/`。GCC 运行时已静态链接，不需要额外 DLL；需要 `g++` 和 `mingw32-make` 在 PATH 中。

Linux（可移植核心 + mock 驱动，用于 CI）：

```bash
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug
```

也可以直接运行 `tools/build.ps1`（Windows）或 `tools/build.sh`（Linux）。

## 快速开始（无需 Cadence）

```bash
# 在仓库根目录运行
ac doctor
ac workflow list
ac workflow cat pcb-review

# 用 mock 驱动完整跑通一条流程
ac run start pcb-review --input testdata/board_a.brd --mock
ac run status <run-id>
ac run events <run-id>

# 查看执行计划与 driver 链（不执行）
ac workflow plan pcb-review --input testdata/board_a.brd --explain-drivers

# 直接跑无状态能力（不需要写 workflow）
ac router autoroute testdata/lesson1.dsn --mock
ac allegro gerber testdata/board_a.brd --mock
ac capability commands

# 交互式工作：进入 workflow 上下文后直接 run/validate/step
ac
# ac> open pcb-review
# pcb-review> run --input testdata/board_a.brd --mock
```

选择输入文件再执行：

```bash
ac file add testdata                  # 批量添加目录下受支持的文件
ac file add --recursive D:\boards     # 递归添加
ac file open                          # 打开资源管理器，拖拽/粘贴路径后 ac file add
ac file view
ac exec pcb-review --mock             # 用队列中的文件执行指定 workflow
ac exec --mock                        # 已 workflow select/open 时省略 id
```

`--home <dir>` 可显式指定工作区根目录；否则依次使用 `AC_HOME`、当前目录或上级目录。

## PCB 验证插件

随仓库提供的插件覆盖 Allegro DRC、DFM、连通性、Capture Design Sync 网表对照、四项 Aurora 分析及 PSpice 仿真。同一项检查可单独执行，也可写进 `.cflow`。批次按照 `jobs.json` 的顺序运行多块板，逐项保留报告、求解日志或波形。

```bash
ac verify drc packs/pcb-verification/examples/board-a.acverify --mock
ac run suite pcb-verification packs/pcb-verification/examples/jobs.json --mock
```

其他工作区可把完整的 `pcb-verification` 目录复制到 `packs/`，下次启动时自动发现。真实运行使用 Windows 和已配置的 Cadence 工程。查看[案例格式、运行条件与实机验收范围](packs/pcb-verification/README.md)。

## 目录

```text
auto-cadence
├─ include/ac, src/          C++20 核心
│  ├─ contracts/             JSON、AST、capability/app/run 模型
│  ├─ workflow/              DSL、表达式、校验、planner
│  ├─ capability/            registry、driver 链
│  ├─ drivers/               mock、cli、desktop(ac-agent)、console、vision
│  ├─ apps/                  需要编排的软件运行时（Router）
│  ├─ engine/                解释器、调用执行、会话、记录
│  ├─ application/           工作区、workflow/run 服务、facade
│  └─ cli/                   CLI 参数、命令、输出
├─ agents/                   Windows Win32/UIA 代理（ac-agent）
├─ workflows/<id>/           workflow.json（AST）+ workflow.cflow（DSL）
├─ capabilities/<id>/        capability.json
├─ apps/<app>/               app.json + locators/*.json
├─ packs/<pack-id>/          插件清单、能力、桌面配方和批次定义
├─ strategies/               Router 参数集
├─ schemas/                  JSON Schema
├─ testdata/                 可安全提交的小样本
└─ tests/                    内置测试
```

## 分层与依赖方向

```text
CLI / script / MCP（薄适配器）
        ↓
Application（workspace、workflow service、run service）
        ↓
Engine（interpreter、call executor、session、recorder）
        ↓
Workflow（AST、DSL、表达式、validator、planner）
        ↓
Capability（manifest、registry、driver chain、verify）
        ↓
Drivers（mock / cli / desktop / console / vision）
        ↓
Cadence GUI / 批处理工具
```

关键约束：Engine 不认识具体软件；软件知识放在 `apps/`、capability manifest 和 driver 参数里。新增 capability、软件或 driver 都是加法。

## Workflow DSL

```text
workflow pcb-review(version: 2, name: "PCB review and Gerber export") {
  params { boards: file[.brd] required }
  vars { OUT_ROOT: join(RUN_DIR, "out") }
  defaults { timeout: 300s; on_error: stop }

  foreach board in boards {
    let out = join(OUT_ROOT, stem(board))

    [open] call allegro.open(input: board) as app
    [ready] wait app.ready(timeout: 180s)

    [drc] call allegro.report.drc(input: board, out: join(out, "drc.txt")) as drc
    [gerber] call allegro.export.gerber(input: board, out: out) as gerber
    assert exists(drc.report), "DRC report missing"
    assert exists(gerber.log), "Gerber did not run"

    [close] call allegro.close(app: app)
  }
}
```

`workflow.json` 是权威格式；`workflow.cflow` 由 formatter 生成。CLI 编辑按节点 id 定位，修改后立即校验并输出 unified diff。

## CLI 一览

```text
file add <path|dir|glob>... / view / del / clear / open
workflow list|cat|view|create|rename|delete|fmt|apply|validate|plan|test
workflow step add|modify|move|delete|enable|disable
workflow var set|delete|list
exec [workflow]                     # run with the selected files
<app> <command> ...                 # capability 自带命令，例如 router autoroute / allegro gerber
run start|suite|status|events|list|cancel|artifacts|artifact
session list|show|close|clean
capability list|view|health|commands|which|run|lint
app list|view|probe|locators
config list|get|set|unset
init
completion bash|zsh|fish|powershell
shell
doctor
debug agent|windows|uia|screenshot
```

直接运行 `ac`（终端环境）进入交互式 shell：`open pcb-review` 进入 workflow 上下文后，可以直接输入 `run`、`validate`、`step add ...`，不必重复 workflow id。支持 Tab 补全、上下左右、历史、`Ctrl` 快捷键和 y/n 确认。

所有命令支持 `--json`。退出码：`0` 成功、`2` 用法错误、`10` 校验/断言失败、`20` 运行失败、`30` 环境不可用。

## 真实 Cadence 运行

1. 设置 Cadence 安装根目录：

   ```powershell
   $env:CADENCE_ROOT = "D:\software\Cadence\SPB_25.1"
   ```

2. 构建 Windows 代理（默认随主工程构建），确认 `ac-agent.exe` 与 `ac.exe` 在同一目录。

3. 先看计划：

   ```powershell
   .\ac.exe workflow plan pcb-review --input D:\data\a.brd --explain-drivers
   ```

4. 执行：

   ```powershell
   .\ac.exe run start pcb-review --input D:\data\a.brd
   ```

当前构建中 `desktop` 驱动覆盖 `launch / capture / close / wait / menu / uia / type`；`cli` 驱动覆盖 Cadence 批处理工具；`console` 与 `vision` 是明确标记的占位扩展点（plan 中显示为 degraded/unavailable，会自动回退）。

## 证据模型

每次 run：

```text
runs/<run-id>/
  plan.json       解析后的 capability、driver 候选与选中项
  events.jsonl    业务事件
  ui-trace.jsonl  每次 driver 尝试、耗时、置信度
  session.json    应用会话快照
  run.json        汇总、错误、产物
  suite-result.json  验证批次的逐案与逐项汇总
  artifacts/      driver 产物（批处理工具输出可能位于工作目录）
```

## 文档

- [架构](docs/ARCHITECTURE.md)
- [CLI](docs/CLI.md)
- [Workflow DSL](docs/WORKFLOW.md)
- [Capability 契约](docs/CAPABILITIES.md)
- [扩展指南](docs/EXTENDING.md)
- [实现状态](docs/STATUS.md)
- [PCB 验证插件](packs/pcb-verification/README.md)
