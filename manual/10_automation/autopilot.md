# Cadence Autopilot

`cadence/autopilot` 是 CLI 驱动的共享执行平台：C++/MaaFramework 负责截图、识别和输入，`CadenceAgent.exe` 负责 Win32/UIA，C# Core 负责 workflow、插件、位置变量、队列和错误策略。项目不再包含自己的图形前端，但继续支持控制 Cadence 产品自身的 GUI。

## 运行

```powershell
cd D:\work_space\Research\Junchi Yan\cadence\autopilot
.\tools\build.ps1 -Test
.\cadence-auto.cmd run pcb-manufacturing --input a.brd --input b.brd --continue-on-error
```

CLI 还支持持久的 `file` / `workflow` / `config` / `exec` 工作区：

```powershell
.\cadence-auto.cmd file add a.brd b.brd
.\cadence-auto.cmd router create reusable-route
.\cadence-auto.cmd router stage add reusable-route route --kind route --passes 25
.\cadence-auto.cmd workflow create my-flow
.\cadence-auto.cmd workflow location set my-flow OUTPUT '${RUN_DIR}/router'
.\cadence-auto.cmd workflow step add my-flow routing --kind plugin --plugin cadence.router --config reusable-route --bind INPUT=INPUT --bind OUTPUT=OUTPUT
.\cadence-auto.cmd workflow step add my-flow copy --kind cli --tool C:\Windows\System32\cmd.exe --arg /c --arg copy --arg /y --arg design.brd --arg copy.bin
.\cadence-auto.cmd exec my-flow --continue-on-error
```

也可以直接进入 workflow 会话，后续命令不需要重复 workflow 名称：

```powershell
.\cadence-auto.cmd workflow open my-flow
```

Workflow 和 Router 的隐藏 UID 在创建时生成。重命名显示 ID 或名称不会断开 Router 引用。

## 套餐

Workflow 是完整流程预设：`locations`、`steps`、`pipeline`、`errorPolicy`、默认参数和资源引用。位置变量最终必须解析成绝对路径，`INPUT` 是文件选择器注入的只读当前文件。Router 是通过 `cadence.router` Plugin 使用的独立配置，位于 `routers/<id>/router.json`；workflow 只保存 `INPUT`/`OUTPUT` 端口绑定。Warning 默认阻止运行，只允许按编号显式忽略，Error 永远阻止。

## 实测

- 两文件 PCB 制造流水线连续执行成功。
- OrCAD X 主窗口截图 + 112 个 UIA 元素。
- MaaFramework `DirectHit → DoNothing` 执行成功。
- 21 个 Core 单元测试通过，包括位置依赖、Warning 门禁、插件端口绑定和隐藏 UID 重命名。

完整说明见 [autopilot/README.md](../../autopilot/README.md)。
