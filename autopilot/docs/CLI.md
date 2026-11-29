# CLI 指令

状态目录默认是 `%LOCALAPPDATA%\CadenceAuto`，可用环境变量 `CADENCE_AUTO_STATE` 覆盖。首次运行会把内置 `profiles/`、`routers/` 和 `plugins/` 复制到同名工作区。

## 交互模式

直接运行 `cadence-auto` 或 `cadence-auto shell` 进入提示符：

```powershell
.\cadence-auto.cmd
```

```text
cadence-auto> file add a.dsn b.dsn
cadence-auto> router capabilities
cadence-auto> gui windows --filter allegro
cadence-auto> exit
```

提示符内输入普通子命令时不带 `cadence-auto` 前缀。支持 `help`、`pwd`、
`cd <目录>`、`cls`、`exit` 和 `quit`。

## 文件

```powershell
cadence-auto file add a.brd b.brd
cadence-auto file add D:\boards\*.brd
cadence-auto file add D:\boards\       # 添加目录内 .brd/.dsn/.mcm/.sip
cadence-auto file view
cadence-auto file del 2
cadence-auto file del D:\boards\a.brd
cadence-auto file clear
cadence-auto file open                 # 打开 Windows 多选文件框
```

## 流水线

```powershell
cadence-auto workflow list
cadence-auto workflow create my-flow --name "我的流程"
cadence-auto workflow open my-flow
cadence-auto workflow rename my-flow renamed-flow --name "重命名后的流程"
cadence-auto workflow location set my-flow OUTPUT '${RUN_DIR}/router'
cadence-auto workflow step add my-flow routing --kind plugin `
  --plugin cadence.router --config reusable-route `
  --bind INPUT=INPUT --bind OUTPUT=OUTPUT
cadence-auto workflow step add my-flow route --kind cli --tool specctra.exe `
  --arg design.dsn --arg -do --arg trace.do --arg -quit --expect trace_final.sts `
  --param product="Allegro PCB Router 6U" --timeout 600 --retries 1
cadence-auto workflow step modify my-flow route --timeout 900 --arg design.dsn
cadence-auto workflow step del my-flow route
cadence-auto workflow view my-flow
cadence-auto workflow view my-flow warnings
cadence-auto workflow warnings my-flow
cadence-auto workflow ignore-warning my-flow F001
cadence-auto workflow select my-flow
cadence-auto -create my-flow --name "快捷创建"   # 等价于 workflow create
```

`kind` 支持 `cli`、`native`、`maa`、`check`、`plugin`。`--param` 用于写入 `nativeArgs`。Plugin 步骤使用 `--plugin`、`--config` 和可重复的 `--bind PORT=LOCATION` 描述端口绑定。

位置变量通过 `workflow location set/list/del` 编辑。变量最终必须解析成绝对路径；`INPUT`、`RUN_DIR`、`RUN_ID`、`WORKFLOW_DIR` 是只读系统变量。支持 `${parent(INPUT)}`、`${filename(INPUT)}`、`${stem(INPUT)}`、`${join(...)}`。

`workflow open <id>` 进入专用会话，提示符为 `workflow(<id>)>`。会话内 `view`、`location`、
`step`、`attach` 和 `exec` 都自动使用当前 workflow。详见
[Workflow 会话与隐藏 UID](WORKFLOW_SESSION.md)。

Workflow 和 Router 的显示 ID/名称可以重命名；内部 `uid` 保持稳定。Router 引用使用
`configUid`，不能用可读 ID 改名来推断引用关系。

完整表达式、端口和 Warning/Error 规则见 [位置变量与插件端口](LOCATIONS.md)。

```powershell
cadence-auto plugin list
cadence-auto plugin view cadence.router
```

## 配置

```powershell
cadence-auto config view
cadence-auto config set versionAction ask       # ask | convert | skip
cadence-auto config set resultPathMode absolute # absolute | relative
cadence-auto config set resultRoot runs
cadence-auto config set continueOnError true
cadence-auto config set ignoreWarnings F001,W001
```

`relative` 模式下，每个输入文件的结果写到它自己所在目录下的 `resultRoot/<run-id>/`，不再集中到一个绝对输出根。

## 执行

```powershell
cadence-auto exec my-flow --continue-on-error
cadence-auto exec my-flow --ignore-warning F001
cadence-auto exec my-flow --location 'OUTPUT=${RUN_DIR}/alternate-router'
cadence-auto exec my-flow --json
```

`exec` 使用当前 `file` 列表中的全部文件，按顺序执行。也可以用 `-file -add`、`-workflow -create`、`-config -set`、`-exec` 的旧式带横杠写法。

执行前会生成 `W V...`、`W F...`、`W P...` 问题，Warning 默认阻止执行。`--ignore-warning` 或 config 中的 `ignoreWarnings` 只对 Warning 生效，Error 永远阻止执行。

内置 `orcad-open-close` 和 `allegro-open-close` 演示完整 GUI 生命周期：启动程序 → 自动选择最高可用产品档位 → 等待主窗口 → 截图 → 关闭窗口/进程。

`orcad-open-design` 在此基础上把当前 `.brd` 作为参数传给 OrCAD X，打开 design 标签页，等待内容加载，导出 UIA 树和截图，然后关闭。

## Router 批处理

Router 的完整命令、非自动布线工序、产品选择和结果文件说明见 [Router CLI](ROUTER_CLI.md)。

```powershell
cadence-auto router capabilities --json
cadence-auto router create demo-route --name "Router 测试" --product "Allegro PCB Router"
cadence-auto router rename demo-route renamed-route --name "重命名后的 Router"
cadence-auto router product view demo-route
cadence-auto router stage add demo-route setup --kind setup --unit mil --clearance 7 --width 7 --grid smart
cadence-auto router stage add demo-route bus --kind bus --mode diagonal
cadence-auto router stage add demo-route fanout --kind fanout --passes 5
cadence-auto router stage add demo-route route --kind route --passes 25
cadence-auto router stage add demo-route clean --kind clean --passes 2
cadence-auto router stage add demo-route output --kind output --routes demo.rte --status demo.sts
cadence-auto router plan demo-route
cadence-auto workflow create board-flow
cadence-auto router attach board-flow demo-route --step routing
cadence-auto exec board-flow
cadence-auto router run demo-route --dsn lesson1.dsn --out .\router-runs
cadence-auto router report <run-dir> --json
cadence-auto router compare <run-a> <run-b>
```

默认产品前缀 `Allegro PCB Router` 会在 UIA 实时读到的产品列表中优先选择 256U，其次 6U、Performance 和其他 Router 项。最终选择从 Cadence 自己生成的 `.did` 复核。

旧版 workflow 若仍有内嵌 `routerPlan`，用 `router migrate <workflow> [--router <id>]` 将它拆成独立 Router 并插入一个引用步骤。迁移前的内嵌格式仍可读取，但新 workflow 不应再写入参数副本。

`critic`、`shield`、`filter`、`center`、`spread`、`testpoints`、`miter` 等阶段在当前本机文档没有落盘精确参数时可以使用 `--raw "..."`，结果会标为 `unverified-syntax`。
