# 许可与启动门禁

## 观察到的产品选择

| 产品 | 本机对话框条目 | 备注 |
|---|---|---|
| Capture/CIS | 13 项，含 OrCAD X Capture / Capture and CIS / PSpice Designer 等 | 对话框标题 `25.1 Capture CIS Product Choices` |
| Allegro PCB Editor | 5 项，含 Enterprise、X Designer Plus、X Artist、X Designer、X Venture | 选择后进入 Start Page |
| OrCAD X/Presto | 3 项：Standard、Professional、Professional Plus | 标题 `Cadence Product Choices` |
| APD | 4 项：Advanced Package Designer、APD Layout、APD Professional、APD Expert | `apd.exe` 复用 Allegro 引擎 |
| Aurora | 2 项：PCB Analysis、PCB Analysis Token (2) | Token 是并发语义 |
| SystemSI/TopWb | 12 项，含 Advanced SI II、Sigrity Enterprise、SystemSI Suite | TopWb 启动框 |
| SystemPI | 4 项：Advanced PI II、Celsius Advanced PTI、SystemPI Token(6)、SystemPI 选项 | TopWb 启动框 |
| SystemTI | 2 项：Celsius Studio Advanced、Advanced V8 | TopWb 启动框 |
| Router | 历史记录 24 项 | 档位按容量/选项 |

## 当前环境状态

2026-11-24 复核：

- `Test-NetConnection localhost:5280` 失败，端口未监听。
- Allegro 产品框可以选择 Enterprise 并进入 Start Page。
- Aurora 在选择产品后弹出 `ERROR(SPMHSY-50): No product licenses found, exiting.`
- APD 在选择产品后弹出同类错误，错误文本指向 `apd -product help`。

因此当前“启动器/产品枚举”是可达的，“实际打开并运行设计”是 blocked。11 月 19 日的历史会话有成功证据，但不应覆盖当前环境状态。

## 自动化建议

1. 启动前检查 `CDS_LIC_FILE` 和目标端口。
2. 启动后先识别产品选择窗口，不要盲目发送后续命令。
3. 记录选择项、是否勾选 default、错误对话框的完整文本。
4. 产品选择后若出现无许可错误，立即标记 `blocked`，不要继续假装设计已打开。
5. 不在自动化中修改 license 文件或伪造 feature。

参见 [自动化安全](../10_automation/safety-concurrency.md)。
