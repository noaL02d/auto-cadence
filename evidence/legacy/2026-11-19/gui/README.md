# Allegro X Toolbox（窗口）

拖文件 → 勾能力 → 开始。窗口只做编排，每个任务在独立目录里执行，互不污染。

## 启动

双击 `launch_gui.cmd`，或：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -STA -File .\app.ps1
```

## 能做什么

任务按组排列，勾选即执行。`brd` 任务只接受 `.brd/.mcm/.sip`，`dsn` 任务只接受 `.dsn`。

**检查与报告**（秒级，不开 GUI）

- 数据库版本/元信息（`dbstat`）
- BOM、DRC、设计摘要、网络表、叠层截面、网络长度、未连接引脚、每网络过孔（`report -v ...`）

**制造输出**

- Gerber（`artwork`，自动生成 `art_param.txt`）
- Excellon 钻孔（`nctape`）
- IPC-2581（叠层/BOM/网络/铜层）
- IPC-356
- PDF 装配图（`pdf_out -r`）

**数据交换**

- 逻辑视图 XML（`extracta -X`）
- IDX 机械交换（`idx_out`）
- DML（`brd2dml`，给 Sigrity）
- 工艺/约束文件（`techfile -w`）

**格式 / 体检**

- 格式升级副本（`allegro_uprev`）
- 数据库体检（`dbdoctor -check_only`）
- 数据库修复 + DRC（`dbdoctor -drc`，输出新文件）

**布线**（DSN）

- 自动布线（fanout → route → clean）
- 只做扇出

**编辑器（自动）**

- 打开并统计（器件/网络/DRC）
- 打开并跑 DRC（`axlDRCUpdate`）

**编辑器（手动）**

- 只打开
- 打开并进入平滑 / 自动布局 / 等长 / 测试点（自动发出命令，后续在 Allegro 里完成）

## 输出

每个 (文件, 任务) 一个目录：

```
<输出目录>\<文件名>__<任务id>\
    design.brd            输入副本
    design_up.brd         升级后的副本（编辑器任务）
    run.log               执行日志
    stdout.txt/stderr.txt 工具原始输出
    result.json           结构化结果
    各种产物               bom.txt / drc.txt / *.drl / *.pdf ...
```

窗口下方实时显示 `run.log` 的等价输出，末尾会打印每个任务的 `-> ok/failed` 汇总。

## 加一个任务

改 `tasks.json`，加一条：

```json
{
  "id": "report_pad",
  "group": "检查与报告",
  "label": "焊盘定义",
  "desc": "report -v pad",
  "applies": ["brd"],
  "runner": "cli",
  "tool": "report.exe",
  "args": ["-v", "pad", "design.brd", "pads.txt"],
  "expect": ["pads.txt"]
}
```

`runner` 支持：

- `cli`：直接调 `tools\bin` 里的工具，工作目录是任务目录，输入固定叫 `design.brd`/`design.dsn`
- `router`：`specctra.exe design.dsn -do <do> -quit`
- `editor`：开 Allegro 跑 `tasks.il` 里的 SKILL 函数（自动 up-rev、自动应答产品选择框）
- `open`：打开后交给人，可带 `command` 自动发出（如 `gloss`）

## 已知限制

1. `allegro -nograph -s` 仍然无授权，编辑器任务必须开窗口。
2. 旧格式板子会静默退回 Start Page；`editor` 任务已自动 `allegro_uprev`。`cli` 任务直接用原文件，所以 `report/artwork` 等对旧板也能跑（它们内部会自动 revise）。
3. 手动任务只负责把命令发出去，后续交互由人完成。
4. 极旧的板子如果 `allegro_uprev` 产出 0 字节，任务会报 `failed`，不会假装成功。

## 自动化测试钩子

窗口支持两个文件钩子（正常使用不需要）：

- `D:\cdx_gui_out\preload.txt`：一行文件路径，启动时自动加入列表
- `D:\cdx_gui_out\autorun.flag`：存在则启动后自动点“开始”

配合 `run_one.ps1` 也可以完全绕过窗口：

```powershell
.\run_one.ps1 -InputFile board.brd -Task report_drc -OutDir D:\out
```
