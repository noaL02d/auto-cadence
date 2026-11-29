# 实现状态

## 已完成

| 项 | 证据 |
|---|---|
| .NET 10 解决方案 | `CadenceAuto.slnx` 构建通过 |
| 前端 | 已移除 WPF；CLI 是唯一项目前端 |
| C++ CadenceAgent | VS 2026 BuildTools 构建通过，Release exe 已复制到 CLI 输出 |
| Win32/UIA | OrCAD X 主窗口截图 + 112 个 UIA 元素 |
| MaaFramework | `DirectHit → DoNothing` 实际执行成功 |
| 多文件队列 | `board_a.brd` + `board_b.brd` 连续执行 |
| 制造产物 | BOM/DRC/摘要/XML/Gerber/钻孔/IPC-2581/PDF/IDX/TCFX/DML |
| Workflow 会话与隐藏 UID | 21 个 xUnit 测试通过；位置变量、Warning 门禁、端口绑定和重命名均有回归覆盖 |
| CLI 工作区 | `file/workflow/config/exec` 已实测：批量文件、创建流水线、添加工序、相对输出、连续执行 |
| 产品选择 | 自动选择列表中的最高可用档位；OrCAD X Professional Plus、Allegro Enterprise PCB Designer、Router 256U 均实测成功 |
| 打开到关闭 | `orcad-open-close`、`allegro-open-close` 从启动、选产品、等主窗口、截图到关闭全流程成功 |
| 打开设计 | `orcad-open-design` 打开 `board_a.brd`，进入 design 标签页，读取 414 个 UIA 元素，截图后关闭 |
| Router 批处理 | `proof-route` 对 lesson1.dsn 完成 100%，unconnected=0，vias=123，产品 256U，生成 `.rte/.sts/.wir/.did/router-result.json` |
| Router 内核 | 产品选择、`.do` 编译、进程控制、`.sts/.did` 解析、结构化结果和多文件输出统一进入 Core |
| Router 工序 | setup、bus、fanout、route、smart_route、clean、read/write/report/output 已暴露；未验证语法必须 `--raw` |
| GUI CLI | UIA 控件树、截图、实时 OCR、菜单弹层 OCR、模板/特征匹配、UIA/OCR/归一化点击和文本输入已实现 |
| Allegro X 实机 | 产品选择、菜单读取与点击、File Viewer、OCR 点击、SKILL `skill 1+1` 返回 `2` 已验证 |
| OrCAD X 实机 | 产品选择、最近设计打开、设计画布、菜单、Command 面板 Tcl 输入和输出 OCR 已验证 |

## 待完成/受限

- 完整 Cadence 菜单模板与实机覆盖受当前许可状态限制；`resources/menus.json` 目前收录 39 个顶层菜单条目。
- MCP/Codex 插件尚未实现。
- OrCAD X 大型设计画布的完整 UIA 树遍历可能受第三方 UI Automation Provider 性能限制；
  推荐按控件类型/名称过滤，或使用截图、OCR 和归一化坐标。
- 当前许可端口 `127.0.0.1:5280` 未监听；CLI 制造链路仍可运行，GUI 编辑器类流程需恢复许可后做完整实机回归。

## 实测命令

```powershell
dotnet build CadenceAuto.slnx
dotnet test CadenceAuto.slnx --no-build
dotnet run --project src\CadenceAuto.Cli -- doctor --json
dotnet run --project src\CadenceAuto.Cli -- run pcb-manufacturing --input ... --input ... --continue-on-error
dotnet run --project src\CadenceAuto.Cli -- run ui-window-capture --input ...
dotnet run --project src\CadenceAuto.Cli -- run maa-window-smoke --input ...
dotnet run --project src\CadenceAuto.Cli -- file add a.brd b.brd
dotnet run --project src\CadenceAuto.Cli -- router create reusable-route
dotnet run --project src\CadenceAuto.Cli -- workflow create demo
dotnet run --project src\CadenceAuto.Cli -- workflow open demo
dotnet run --project src\CadenceAuto.Cli -- workflow location set demo OUTPUT '${RUN_DIR}/router'
dotnet run --project src\CadenceAuto.Cli -- workflow step add demo routing --kind plugin --plugin cadence.router --config reusable-route --bind INPUT=INPUT --bind OUTPUT=OUTPUT
dotnet run --project src\CadenceAuto.Cli -- exec demo --continue-on-error
```
