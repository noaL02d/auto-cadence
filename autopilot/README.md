# Cadence Autopilot

CLI 驱动的 Cadence 自动化平台：C++ 自动化内核 + C# Core + Workflow/Plugin 运行时。

## 当前实现

```mermaid
flowchart LR
    User["CLI / CI / AI"] --> CLI["CadenceAuto.Cli<br/>session · batch · GUI automation"]
    CLI --> Core["CadenceAuto.Core<br/>workflow · locations · plugins · validation · runs"]
    Core --> Store["profiles / routers / plugins"]
    Core --> Router["RouterCompiler<br/>RouterRunner"]
    Core --> Steps["CLI · Maa · native · check"]
    Steps --> Agent["CadenceAgent.exe<br/>Win32 / UIA / capture / input"]
    Steps --> Maa["MaaFramework<br/>template / OCR / pipeline"]
    Router --> Agent
    Agent --> Cadence["Cadence products"]
    Maa --> Cadence
    Core --> Result["run.json<br/>events.jsonl<br/>artifacts"]
```

完整的分层图、数据模型、执行时序和 Plugin 端口图见 [架构文档](docs/ARCHITECTURE.md)。

## 启动

先构建：

```powershell
.\tools\build.ps1
```

然后：

```powershell
.\cadence-auto.cmd doctor
.\cadence-auto.cmd profile list
.\cadence-auto.cmd run pcb-manufacturing --input D:\data\a.brd --input D:\data\b.brd --out .\runs --continue-on-error
```

## 套餐

每份 workflow 是 `profiles/<id>/profile.json`，包含：

- `locations`：workflow 自己的命名位置变量。
- `steps`：按顺序执行的 CLI / native / Maa / check / plugin 步骤。
- `pipeline`：MaaFramework 节点。
- `errorPolicy`：错误分类、默认动作、允许动作、重试和恢复步骤。
- `assets`：模板/OCR/截图引用。

Workflow 和 Router 是普通 JSON 文件，可直接编辑；CLI 提供创建、复制、校验、查看、位置变量和端口绑定命令。

路径变量最终必须解析成绝对路径。`INPUT` 是文件选择器注入的只读当前文件；位置变量之间可以互相引用：

```json
"locations": {
  "OUTPUT": "${RUN_DIR}/router",
  "ROUTED_RTE": "${OUTPUT}/final.rte"
}
```

支持 `${INPUT}`、`${parent(INPUT)}`、`${filename(INPUT)}`、`${stem(INPUT)}` 和 `${join(...)}`。所有输入都是绝对路径，不允许 `./output` 这类真正意义上的相对路径。

Router 作为通用插件执行，独立配置保存在 `routers/<id>/router.json`。Workflow 只保存插件与端口绑定：

```json
{
  "id": "autoroute",
  "kind": "plugin",
  "plugin": "cadence.router",
  "config": "router-autoroute",
  "bindings": {
    "INPUT": "INPUT",
    "OUTPUT": "OUTPUT"
  }
}
```

修改 `router.json` 后，所有引用它的 workflow 在下一次执行时都会使用新参数。Workflow 不保存 Router 参数副本，也不保存运行后的具体路径。

执行前会检查位置变量、文件类型和端口绑定。Warning 默认阻止运行，可通过编号明确忽略：

```text
WARNING W F001
WARNING W V001
WARNING W V002
WARNING W P001
WARNING W F002
ERROR   E V001
ERROR   E V002
ERROR   E V003
ERROR   E V004
```

`workflow view <id>` 显示解析后的绝对路径和全部问题；`workflow view <id> warnings` 只查看问题。

## CLI 工作区

CLI 不再要求每次重复传输入和套餐，而是持久化当前文件列表、用户流水线和默认配置：

```powershell
.\cadence-auto.cmd file add a.brd b.brd
.\cadence-auto.cmd file view
.\cadence-auto.cmd router create reusable-route
.\cadence-auto.cmd router stage add reusable-route route --kind route --passes 25
.\cadence-auto.cmd workflow create my-flow --name "我的流程"
.\cadence-auto.cmd workflow location set my-flow OUTPUT '${RUN_DIR}/router'
.\cadence-auto.cmd workflow step add my-flow routing --kind plugin `
  --plugin cadence.router --config reusable-route `
  --bind INPUT=INPUT --bind OUTPUT=OUTPUT
.\cadence-auto.cmd workflow view my-flow
.\cadence-auto.cmd config set resultPathMode relative
.\cadence-auto.cmd config set resultRoot cadence_results
.\cadence-auto.cmd exec my-flow --continue-on-error
```

运行时可以临时覆盖位置变量，不修改 workflow：

```powershell
.\cadence-auto.cmd exec my-flow --location 'OUTPUT=${RUN_DIR}/alternate-router'
```

完整语法见 [CLI 指令](docs/CLI.md) 和 [Router CLI 与内核](docs/ROUTER_CLI.md)。

可以像打开 Python 环境一样进入一个 workflow 会话：

```powershell
.\cadence-auto.cmd workflow open my-flow
```

```text
workflow(my-flow)> location set OUTPUT '${RUN_DIR}/router'
workflow(my-flow)> attach reusable-route --step routing
workflow(my-flow)> view warnings
workflow(my-flow)> exec --continue-on-error
workflow(my-flow)> close
```

会话内 workflow ID 是隐式的，不需要重复输入。`workflow open` 还会记录当前 workflow，因此普通
命令模式下的 `exec` / `workflow view` 也可以省略 workflow 名称。

Workflow 和 Router 都带有隐藏的稳定 `uid`。显示 ID 和名称可以随时修改：

```powershell
.\cadence-auto.cmd workflow rename my-flow new-flow --name "新的显示名"
.\cadence-auto.cmd router rename reusable-route new-route --name "新的 Router 名称"
```

重命名会移动可读目录，但 workflow 对 Router 的 `configUid` 引用保持稳定。

不附加参数启动即可进入交互模式，之后不必重复输入 `cadence-auto`：

```powershell
.\cadence-auto.cmd
```

```text
cadence-auto> file view
cadence-auto> router list
cadence-auto> router capabilities
cadence-auto> gui windows --filter allegro
cadence-auto> exit
```

交互模式支持 `help`、`pwd`、`cd <目录>`、`cls` 和 `exit`/`quit`。

## 交互式 GUI 控制

项目不再包含自己的图形前端。这里描述的是通过 CLI 控制 Cadence 产品自身的 GUI，
该能力仍由 `CadenceAgent.exe`、UIA 和 MaaFramework 提供。

`cadence-auto gui` 提供面向真实窗口的单命令和交互式控制。窗口选择、UIA 控件树、
截图、OCR、模板/特征匹配、点击、输入、Allegro SKILL 和 OrCAD X Tcl 均可直接调用。
坐标按当前窗口客户区、UIA 控件矩形或实时 OCR 识别框计算，不保存固定屏幕坐标。

```powershell
.\cadence-auto.cmd gui tree --target allegro --type MenuItem
.\cadence-auto.cmd gui inspect --target orcadx --ocr --out orcadx.png
.\cadence-auto.cmd gui menu --target allegro --name File
.\cadence-auto.cmd gui click-text --target allegro --text "^File Viewer"
.\cadence-auto.cmd gui skill --target allegro --expr "1+1"
.\cadence-auto.cmd gui tcl --target orcadx --x 0.12 --y 0.695 --text "puts HELLO_CODEX"
.\cadence-auto.cmd gui shell --target allegro
```

详见 [Cadence GUI 自动化 CLI](docs/GUI_CLI.md)。

## 状态

已验证：

- MaaFramework `DirectHit → DoNothing` 成功执行。
- OrCAD X Professional Plus 主窗口：C++ Agent 截图 1.4 MB，UIA dump 112 个元素。
- `orcad-open-close`：自动启动 OrCAD X、选择最高可用 Professional Plus、等待主窗口、截图、关闭，成功。
- `allegro-open-close`：自动启动 Allegro、选择最高可用 Enterprise PCB Designer、等待主窗口、截图、关闭，成功。
- `orcad-open-design`：向 OrCAD X 传入 `.brd`，选择 Professional Plus，打开 design 标签页并渲染 PCB，导出 414 个 UIA 元素，截图后关闭，成功。
- Router 产品自动选择：MFC 使用实时 UIA 序号 + 键盘导航，并校验选中状态；实测选中 `Allegro PCB Router 256U L with ADV and DFM Option and HP Option`，并从 `.did` 复核。
- Router 完整基线：setup → bus diagonal → fanout → route → clean → output，lesson1 完成率 100%、未连接 0、过孔 123。
- Router 结构化结果：`router-result.json` 固化产品、完成率、未连接、过孔、Manhattan 比、pass 表和产物。
- Router CLI 非自动布线：setup、bus、fanout、route/smart_route、clean、read/write、report、output；未验证语法必须显式 `--raw`。
- 两文件 `pcb-manufacturing` 连续执行，生成报告、Gerber、钻孔、IPC-2581、PDF、IDX、techfile、DML。
- OrCAD X 与 Allegro X 产品选择、主窗口、菜单、截图、OCR 和命令输入实机验证。
- Allegro SKILL `skill 1+1` 返回 `2`；OrCAD X Tcl `puts HELLO_CODEX` 结果可从日志 OCR 读回。
- 21 个 Core 单元测试通过，包括位置依赖、Warning 门禁、插件端口绑定和隐藏 UID 重命名。

未完成/待许可：

- 完整 Cadence 菜单库的模板和实机回归仍受许可/窗口可达性影响。
- MCP/Codex 插件为第二阶段，尚未实现。

## 文档

- [架构](docs/ARCHITECTURE.md)
- [Workflow 会话](docs/WORKFLOW_SESSION.md)
- [位置变量与插件端口](docs/LOCATIONS.md)
- [实现状态](docs/STATUS.md)
- [第三方依赖](THIRD_PARTY_NOTICES.md)
