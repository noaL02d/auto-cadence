# Router 多文件队列实测

本目录验证不传 `--dsn`，直接从持久化 `file` 队列连续执行同一条 Router 流水线。

## 输入

- `sample-a.dsn`：随装 `lesson1.dsn` 的副本
- `sample-b.dsn`：随装 `lesson1.dsn` 的副本

## 执行

```powershell
cadence-auto file clear
cadence-auto file add sample-a.dsn sample-b.dsn
cadence-auto router run final-route --out .\results
```

## 结果

- 运行状态：`Succeeded`
- 文件数：2
- 两个文件均使用 `Allegro PCB Router 256U L with ADV and DFM Option and HP Option`
- 两个文件完成率均为 100%
- 顺序：`sample-a.dsn` 完成后才开始 `sample-b.dsn`

证据文件：

- `run.json`：两次文件运行、步骤状态、Router 结果和产物。
- `events.jsonl`：`file-started` / `file-finished` 顺序。
- `hashes.sha256`：证据哈希。
