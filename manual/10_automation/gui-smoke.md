# GUI 冒烟记录（2026-11-24）

## 环境

- 安装：`D:\software\Cadence\SPB_25.1`
- GUI 版本：25.1-2025-P001
- `CDS_LIC_FILE=5280@localhost`
- 端口 5280：未监听

## 已观察窗口

| 应用 | 窗口/标题 | 结果 |
|---|---|---|
| Capture | `25.1 Capture CIS Product Choices` | 13 项；选择后主窗口曾无响应，记录为 UI 风险 |
| Allegro PCB Editor | `Cadence 25.1 ALLEGRO Product Choices` | 5 项；选择 Enterprise 后进入 Start Page |
| OrCAD X | `Cadence Product Choices` | 3 项：Standard/Professional/Professional Plus |
| Aurora | `25.1 Sigrity Aurora Product Choices` | 2 项；选择后报 `No product licenses found` |
| APD | `Cadence 25.1 ALLEGRO Product Choices` | 4 项；选择后报无许可 |
| SystemSI/TopWb | `Cadence Topology Workbench Product Choices` | 12 项 |
| SystemPI | 同上 | 4 项 + SystemPI 选项 |
| SystemTI | 同上 | 2 项：Celsius Studio Advanced/Advanced V8 |
| Model Editor | `25.1 PSpice Model Editor Product Choices` | 5 项；无许可后 licensing error |
| Padstack Editor | `Padstack Editor` | 启动成功，默认 Thru Pin/Mils/1 位 |
| DB Doctor | `25.1 Physical Design Database Health Monitor` | 启动成功，含 Check/Output/DRC 选项 |
| Free Viewer | `(Read only) Allegro Free Physical Viewer` | 启动成功，只读 |
| Library Creator | `Connection Error` + `Allegro ECAD-MCAD Library Creator` | 客户端启动，库连接失败 |
| Model Integrity | `Model Integrity` | 启动成功，含 Validation/Project Workspace |
| PCB3D | 无稳定窗口 | 需要设计/模型上下文 |
| 3DVU | `3DVU.exe - 系统错误` | 直接启动失败 |

## 结论

“产品选择框可枚举”与“实际设计会话可用”必须分开记录。当前许可服务停止时，Aurora/APD 的 blocked 状态是真实状态，不应被历史成功覆盖。
