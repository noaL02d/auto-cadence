# GUI 冒烟记录（2026-11-24）

## 环境

- 安装：`D:\software\Cadence\SPB_25.1`
- GUI 版本：25.1-2025-P001
- `CDS_LIC_FILE=5280@localhost`
- 端口 5280：未监听

## 观察

| 应用 | 窗口/标题 | 结果 |
|---|---|---|
| Capture | `25.1 Capture CIS Product Choices` | 13 项；主窗口曾无响应 |
| PCB Editor | `Cadence 25.1 ALLEGRO Product Choices` | 5 项；Enterprise 后进入 Start Page |
| OrCAD X | `Cadence Product Choices` | 3 项 |
| Aurora | `25.1 Sigrity Aurora Product Choices` | 2 项；选择后无许可错误 |
| APD | `Cadence 25.1 ALLEGRO Product Choices` | 4 项；选择后无许可错误 |
| SystemSI/TopWb | `Cadence Topology Workbench Product Choices` | 12 项 |
| SystemPI | 同上 | 4 项 |
| SystemTI | 同上 | 2 项 |
| Model Editor | `25.1 PSpice Model Editor Product Choices` | 5 项；licensing error |
| Padstack Editor | `Padstack Editor` | 启动成功 |
| DB Doctor | `25.1 Physical Design Database Health Monitor` | 启动成功 |
| Free Viewer | `(Read only) Allegro Free Physical Viewer` | 启动成功 |
| Library Creator | `Connection Error` + 工作区 | 库连接失败 |
| Model Integrity | `Model Integrity` | 启动成功 |
| PCB3D | 无稳定窗口 | 需要设计/模型上下文 |
| 3DVU | `3DVU.exe - 系统错误` | 直接启动失败 |

## 错误原文

`ERROR(SPMHSY-50): No product licenses found, exiting. If you used -product option, or selected a product license to use as default, use 'allegro -product help' for list of available products.`

Aurora 与 APD 的同一条错误分别指向 `allegro` 与 `apd` 的产品帮助，说明启动器最终仍走共享 Allegro 许可体系。
