# Router lesson1 实测

本目录保存 2026-11-26 的 SPB 25.1 Router 全链路结果。输入使用随装 `lesson1.dsn` 的副本，安装目录样本未修改。

## 结论

- 产品：`Allegro PCB Router 256U L with ADV and DFM Option and HP Option`
- 产品证据：`router.did` 中的 `select_product`
- 完成率：100%
- 未连接：0
- 过孔：123
- Manhattan 比：1.0815
- 阶段：setup → bus diagonal → fanout 5 → route 25 → clean 2 → output

## 文件

- `run.json`：多文件运行、步骤与错误状态。
- `router-result.json`：结构化 Router 指标、产品、pass 和产物。
- `router.do`：实际执行的 `.do`。
- `final.sts`：Cadence 原始状态报告。
- `final.rte`：布线几何。
- `best.wir`：最优中间状态。
- `router.did`：Cadence 自己记录的命令行和产品选择。
- `router.stdout.txt`、`router.stderr.txt`：进程输出。
- `events.jsonl`：运行事件流。
- `router-report.json`：`router report --json` 的独立输出。
- `router-capabilities.json`：当前 typed / unverified-syntax 工序清单。
- `compare-before-after.json`：误选产品基线与此轮 256U 运行的差异。
- `hashes.sha256`：关键输入输出与证据文件的 SHA-256。

修复前的产品误选基线使用 `Allegro Package Designer L`，完成率同为 100%，但过孔为 193。修复后使用 Router 256U，过孔为 123；差异见 `compare-before-after.json`。

`demo.sts`、`demo.rte`、`11262136.did` 是同一轮修复前的保留证据，用于证明产品误选问题；最终结论以 `final.*`、`router.did` 和 `router-report.json` 为准。

复跑命令：

```powershell
cadence-auto router run proof-route `
  --dsn D:\software\Cadence\SPB_25.1\share\specctra\tutorial\lesson1.dsn `
  --out D:\router-results
```
