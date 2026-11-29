# Router 工作流

## 阶段

`Setup → Pre_Route_Fanout → Pre_Route_Seed_Vias → Pre_Route_Bus_Routing → Route → Clean → Post_Route_*`

## 输入输出

| 阶段 | 输入 | 输出 | 观察 |
|---|---|---|---|
| Setup | DSN、规则、层 | 内部设计 | 产品档位 |
| Fanout | 器件、via/grid | 扇出走线/过孔 | 未连接数可能仍很高 |
| Route | guide/assign/push | pass 迭代 | 冲突应下降 |
| Clean | 已布线设计 | 更少过孔/更整洁 | 也可能出现 Fail |
| Post | 测试点/倒角/屏蔽 | 后处理结果 | 需重新 DRC |

## 自动化契约

```powershell
cadence-auto router create demo-route --product "Allegro PCB Router" --unit mil
cadence-auto router stage add demo-route setup --kind setup --clearance 7 --width 7 --grid smart
cadence-auto router stage add demo-route bus --kind bus --mode diagonal
cadence-auto router stage add demo-route fanout --kind fanout --passes 5
cadence-auto router stage add demo-route route --kind route --passes 25
cadence-auto router stage add demo-route clean --kind clean --passes 2
cadence-auto router stage add demo-route output --kind output --routes final.rte --status final.sts
cadence-auto router run demo-route --dsn lesson1.dsn --out D:\router-results
```

必须记录产品选择、`.do` 回显、`.sts` 报告、`.wir` 检查点和退出码。GUI/MCP 与 CLI 共用 `RouterPlan`、`RouterCompiler` 和 `RouterRunner`；产品从实时 UIA 列表选择，最终从 Cadence 生成的 `.did` 复核。
