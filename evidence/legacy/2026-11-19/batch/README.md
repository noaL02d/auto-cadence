# Allegro X 批量调用（带弹窗监督）

目标：用脚本批量调用 Allegro 的布局/布线能力；即使必须开着 GUI，也能在出现产品选择、版本转换、许可错误或未知弹窗时**及时识别、应答、记录并继续下一块板**。

## 结构

| 文件 | 作用 |
|---|---|
| `supervisor.ps1` | 核心监督器：启动进程 → 轮询窗口 → 分类弹窗 → 执行动作 → 记录/截图 |
| `policy.json` | 弹窗规则：致命/可接受关键字、产品名、Router 产品前缀 |
| `run_editor_batch.ps1` | PCB Editor 批处理：`allegro.exe design.brd -s run.scr` |
| `run_router_batch.ps1` | 自动布线批处理：`specctra.exe design.dsn -do trace.do -quit` |
| `probe.il` / `probe.scr` | 最小 SKILL 探针：读器件/网络/DRC 数并落盘 |
| `uia_qt.ps1` | 单独驱动 Qt 产品选择框（调试用） |
| `uia_windows.ps1` | 列出 UIA 顶层窗口（调试用） |

每个 editor 任务在打开前会先跑一次 `allegro_uprev design.brd design_up.brd`（官方无界面升级工具，dbdoctor 的包装），再打开升级后的副本。

## 识别与应答

三类窗口，三种手段：

| 窗口类型 | 例子 | 识别方式 | 动作 |
|---|---|---|---|
| Qt 对话框 | `Cadence 25.1 ALLEGRO 产品选择` | UIA：`AutomationId=productsList` / Button | **真实鼠标点击**列表项（`SelectionItemPattern.Select()` 在这个 Qt 列表上不生效），再点“确定” |
| MFC 对话框 | `Allegro PCB Router ... Product Selection` | Win32：`#32770` + `ListBox` | `LB_FINDSTRING` + `LB_SETCURSEL` + `BM_CLICK` |
| 未知弹窗 | 版本提示、缺库提示 | UIA/Win32 文本 | 截图存 PNG、按策略点第一个按钮、写日志 |

规则引擎（`policy.json`）：按 `priority` 从小到大匹配，第一条命中的规则执行。匹配条件可组合 `kind`（uia/win32）、`class`、`title`、`text`（正则）、`has_automation_id`、`has_control`。

内置规则：

| id | 匹配 | 动作 |
|---|---|---|
| `license-fatal` | 文本含 `no licenses` / `license error` / `许可证不可用` | 截图 + `abort`，该板判 `fatal_dialog` |
| `qt-product` | Qt 窗口 + `productsList` | 鼠标点选 `Allegro X Designer Plus`，再点确定 |
| `mfc-product` | `#32770` + `ListBox` | `LB_FINDSTRING` 选中 `Allegro PCB Router 6U`，再点 Select |
| `upgrade-accept` | 文本含 `convert` / `upgrade` / `升级` / `转换` | 点“是/确定/继续” |
| `readonly-info` | 文本含 `read-only` / `只读` | 点第一个按钮 |
| `drc-warning` | 文本含 `DRC` / `clearance` / `violation` | 点第一个按钮，截图 |

动作类型：`select_product`、`select_list_item`、`click_button`（按文本正则或序号）、`send_keys`、`close`、`abort`、`none`。

没有命中任何规则时：按 `defaults.unknown_action`（`click_first` / `none` / `abort`）处理，截图，并把一条可直接粘进 `policy.json` 的规则草稿写进 `unknown_dialogs.json`。这样跑几次就能把新弹窗逐步收编成固定策略。

两个辅助工具：

- `-Observe`：只观察、不点击，所有弹窗都截图并记录，用来安全地发现新弹窗。
- `policy_selftest.ps1`：不开 GUI，直接用合成上下文验证每条规则命中顺序。

加一条自己的规则，比如“保存修改？”一律选不保存：

```json
{
  "id": "save-changes",
  "priority": 60,
  "match": { "text": "(?i)save changes|保存修改" },
  "action": { "type": "click_button", "text": "(?i)^(否|no|不保存)" },
  "capture": false
}
```

调参流程：先 `-Observe` 跑一遍 → 看 `unknown_dialogs.json` 里的规则草稿 → 改 `policy.json` → 跑 `policy_selftest.ps1` → 再实跑验证。

监督器每 600 ms 轮询一次；只对“未知/致命”弹窗截图；不启动子进程。主窗口按标题特征（`.brd` / `.dsn` / `Project:` / `Designer Plus` / `PCB Router`）排除，避免误点。

## 实测结果（2026-11-21）

### 自动布线（`specctra.exe`）

| 设计 | 结果 | 用时 | 完成度 | 未布通 | vias |
|---|---|---|---|---|---|
| lesson1.dsn | ok | 4.8 s | 100% | 0 | 176 |
| lesson2.dsn | ok | 6.2 s | 100% | 0 | 211 |
| lesson3.dsn | ok | 6.4 s | 100% | 0 | 177 |
| lesson4.dsn | ok | 6.3 s | 100% | 0 | 206 |

4/4 跑通，每块只出现一次产品选择框。

### PCB Editor（`allegro.exe -s`）

| 板子 | 大小 | 结果 | 用时 | 器件/网络 |
|---|---|---|---|---|
| cds_routed_25.1.brd | 855 KB | ok | 11.2 s | 56 / 110 |
| fulladd.brd | 289 KB | ok | 10.1 s | 4 / 18 |
| Cadence_Demo.brd | 13.6 MB | ok | 11.0 s | 355 / 374 |
| BBB_RevD_250403.brd | 43.8 MB | ok | 16.1 s | 458 / 346 |

后两块最初停在 Start Page（标题变成 `Allegro X Designer Plus 25.1 (P001)`），`axlDBGetDesign` 为空。原因不是文件损坏，而是**旧格式**：`extracta` 对两者都打印 `Revising design for compatibility with current software`，GUI 直接打开时会静默退回 Start Page，不弹任何对话框。加了一步 `allegro_uprev` 之后，两块都能正常加载（各 1 个 warning、0 error）。

四块板现在都是 `ok`，且 `upreved=True`。

## 用法

```powershell
# 自动布线：管道分隔，路径可带空格
.\run_router_batch.ps1 -Designs "a.dsn|b.dsn" -OutRoot D:\runs\router

# PCB Editor：打开、跑 SKILL、退出
.\run_editor_batch.ps1 -Boards "a.brd|b.brd" -OutRoot D:\runs\editor
```

输出：

- `<OutRoot>\<name>\supervisor.log`：每个弹窗一行（时间、分类、标题、动作）
- `<OutRoot>\<name>\dialog_*.png`：未知/致命弹窗截图
- `<OutRoot>\<name>\allegro.jrl`：Allegro 自己的命令日志（含每条 SKILL 的返回值）
- `<OutRoot>\results.json` / `summary.csv`：汇总

## 已知限制

1. **`-nograph` 仍不可用**：本机 `allegro -nograph -s` 直接 `No licenses available`，走的是另一条 license 特性；必须开 GUI。
2. **旧格式必须 up-rev**：不做这一步，GUI 会静默退回 Start Page，连弹窗都没有。批处理已自动执行；`uprev.txt` 里保留 `1 warnings, 0 errors detected` 这样的结果。
3. **产品框每次都会弹**：勾选“用作默认值”可消除，但会改用户偏好，脚本默认不勾。
4. **真实鼠标点击会移动光标**：批处理期间不要抢占鼠标。
5. **UIA 的 `Select()` 对该 Qt 列表无效**：必须用坐标点击；列表项有 `BoundingRectangle`，已封装成 `Click-Element`。
