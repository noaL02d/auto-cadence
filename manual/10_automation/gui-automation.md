# GUI 自动化

## 启动前

- 确认 executable 路径和版本。
- 确认 `CDS_LIC_FILE` 与许可端口。
- 为目标会话准备独立工作目录和设计副本。
- 记录当前所有 Cadence 窗口，避免把旧窗口当作新会话。

## 产品选择

对话框标题和控件树因产品而异：

| 入口 | 标题 | 列表 |
|---|---|---|
| `allegro.exe` | `Cadence 25.1 ALLEGRO Product Choices` | 5 项 |
| `apd.exe` | `Cadence 25.1 ALLEGRO Product Choices` | 4 项 |
| `aurora.exe` | `25.1 Sigrity Aurora Product Choices` | 2 项 |
| `Capture.exe` | `25.1 Capture CIS Product Choices` | 13 项 |
| `orcadx.exe` | `Cadence Product Choices` | 3 项 |
| `SystemSI.exe` / `TopWb.exe` | `Cadence Topology Workbench Product Choices` | 12 项 |
| `SystemPI.exe` | 同上 | 4 项 |
| `SystemTI.exe` | 同上 | 2 项 |
| `ModelEd.exe` | `25.1 PSpice Model Editor Product Choices` | 5 项 |

## 操作策略

1. 用窗口标题定位对话框，不用固定坐标。
2. 优先用 AX list item；AX 不支持点击时用键盘/坐标兜底。
3. 选择后等待主窗口或错误框出现；不要立刻发送菜单命令。
4. 记录产品名、是否勾选 default、错误文本。
5. 关闭所有测试窗口，避免占用 token 和文件锁。

## 当前证据

本轮复核已读取 Capture、PCB Editor、OrCAD X、Aurora、APD、SystemSI/PI/TI、Model Editor 的产品框；Aurora/APD 无许可错误被保留。详见 [GUI 冒烟证据](../../evidence/gui-smoke.md)。
