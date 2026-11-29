# Cadence GUI 自动化 CLI

本项目没有自己的图形前端。本页的“GUI”指的是被自动化的 Cadence 产品窗口。

`cadence-auto gui` 直接调用 `CadenceAgent.exe`、Windows UI Automation 和
MaaFramework 视觉识别，不依赖固定屏幕坐标。窗口标题、DPI、窗口大小和菜单位置
都可以在运行时变化。

## 识别顺序

1. UI Automation：按名称、AutomationId、控件类型和可编辑属性定位标准控件。
2. OCR：识别当前窗口及同一进程的菜单/弹层文字，返回实时识别框。
3. 模板/特征匹配：对自绘图标使用 `TemplateMatch` 或对尺寸变化更稳健的
   `FeatureMatch`。
4. 归一化点击：所有坐标均按当前窗口客户区重新计算。

## 选择窗口

```powershell
cadence-auto gui windows
cadence-auto gui windows --filter Allegro
cadence-auto gui tree --target allegro --type MenuItem
cadence-auto gui tree --target orcadx --type Edit
```

`--target` 支持 `orcadx`、`capture`、`allegro`、`router`、`cadence`。
也可以使用 `--process`、`--title`、`--hwnd` 精确选择。

## 读取 GUI

```powershell
# 窗口信息、截图、UIA 控件树和 OCR
cadence-auto gui inspect --target allegro --out allegro.png --ocr

# 只导出 UIA 树
cadence-auto gui tree --target allegro --type MenuItem --json

# 读取 OCR 文本
cadence-auto gui ocr --target orcadx --text "invalid command"
cadence-auto gui ocr --target orcadx --roi 0,0,1200,1000
```

UIA 输出包含控件类型、名称、AutomationId、值、位置、焦点、可调用、可编辑和
选中状态。CAD 设计画布很大时，使用 `--type` 或 `--name` 限制查询范围。

## 点击

```powershell
# 通过 UIA 文字、AutomationId 或控件类型点击
cadence-auto gui click --target allegro --name "^File$" --type MenuItem
cadence-auto gui click --target orcadx --name "^OK$" --type Button

# 打开顶层菜单。Qt/MFC 菜单优先使用真实 Alt+助记键
cadence-auto gui menu --target allegro --name File

# OCR 定位后点击。适用于自绘控件和菜单弹层
cadence-auto gui click-text --target allegro --text "^File Viewer"

# 模板/特征匹配后点击
cadence-auto gui click-image --target allegro --template controls\ok.png --mode feature

# 当前客户区内的归一化坐标
cadence-auto gui click --target allegro --x 0.5 --y 0.25
```

## 输入命令

Allegro PCB Editor：

```powershell
cadence-auto gui skill --target allegro --expr "1+1"
cadence-auto gui skill --target allegro --file .\scripts\check.il

# 从命令面板标题定位其后的可编辑输入行
cadence-auto gui skill --target allegro --focus-after-id "SPBCommandPrompt" `
  --focus-type Edit --focus-editable --expr "axlVersion('version)"
```

OrCAD X Layout 使用 Tcl 命令面板。先展开 `Command` 面板，或用归一化坐标聚焦：

```powershell
cadence-auto gui tcl --target orcadx --x 0.12 --y 0.695 --text "puts HELLO_CODEX"
cadence-auto gui command --target orcadx --text "some command" [--no-enter]
```

`input --text` 只输入文本，不自动回车；`command` 默认输入并回车。

## 交互模式

```powershell
cadence-auto gui shell --target allegro
```

会话状态保留当前目标。常用行内命令：

```text
tree --type MenuItem
click --name "^File$"
ocr --text "Route"
skill --expr "1+1"
target orcadx
quit
```

## 视觉模型

OCR 使用 MaaCommonAssets 的 PP-OCR v4 英文识别模型。模型可由以下脚本重新安装：

```powershell
.\tools\install-ocr-models.ps1
```

模板文件放在 `resources/vision/templates/`。在相同 DPI 下使用
`TemplateMatch`，窗口大小/缩放可能变化时优先使用 `FeatureMatch`。对于文字菜单，
优先使用 OCR 或 UIA。

## 已验证

2026-11-27 在本机 SPB 25.1 完成：

- Allegro Enterprise PCB Designer 产品框读取和自动选择。
- OrCAD X Professional Plus 产品框读取、选择和主窗口启动。
- 两个产品的菜单树读取、Alt+助记键打开、UIA 子菜单点击。
- 截图、实时 OCR、OCR 文字点击、菜单弹层 OCR。
- Allegro `skill 1+1` 执行并返回 `2`。
- OrCAD X Tcl 命令 `puts HELLO_CODEX` 执行，并从日志 OCR 读回结果。
- OrCAD X 最近设计通过 OCR 点击打开，设计画布与 Constraints 面板可读取。

