# 一次 autoroute 能“看到”什么：实测记录

## 实验配置

| 项 | 值 |
|---|---|
| 路由器 | `tools\bin\32bit\specctra.exe` = **Allegro PCB Router v25-1-0 (2025/08/25)** |
| 产品 | `Allegro PCB Router 6U with ADV and DFM Option and HP Option` |
| 设计 | `share\specctra\tutorial\ar2u\lesson1.dsn`（66 nets / 217 connections / 2 signal + 2 power layers，副本） |
| 脚本 | `trace.do`：`fanout 5` → `route 25` → `clean 2` → `route 50 16` → `clean 4` |
| 运行 | `specctra.exe lesson1.dsn -do trace.do -quit -s trace_monitor.sts` |
| 结果目录 | `run5/`（自动化跑）；`work/`（第一次人工点选跑） |

## 结果 1：pass 历史（路由器自己写的）

```
|     Pass     |   Conflicts |    |     |     |     |    |Red|      CPU Time     |
|   Name   |No.| Cross| Clear|Fail|Unrte| Vias|XTalk|Len.| % |  Pass   |  Total  |
|----------+---+------+------+----+-----+-----+-----+----+---+---------+---------|
| Fanout   |  1|     0|     0|   0|  177|  173|    0|   0|   |  0:00:00|  0:00:00|
| Route    |  2|   474|    71|   0|    0|  141|    0|   0|  0|  0:00:00|  0:00:00|
| Route    |  3|   229|    19|   0|    0|  141|    0|   0| 54|  0:00:01|  0:00:01|
| Route    |  4|   162|    13|   1|    0|  148|    0|   0| 29|  0:00:00|  0:00:01|
| Route    |  5|    36|     5|   0|    0|  174|    0|   0| 76|  0:00:00|  0:00:01|
| Route    |  6|     1|     0|   0|    0|  198|    0|   0| 97|  0:00:01|  0:00:02|
| Route    |  7|     0|     0|   0|    0|  200|    0|   0|100|  0:00:00|  0:00:02|
| Clean    |  8|     0|     0|   0|    0|  191|    0|   0|   |  0:00:00|  0:00:02|
| Clean    |  9|     0|     0|   1|    0|  184|    0|   0|   |  0:00:00|  0:00:02|
| Route    | 10|     0|     0|   0|    0|  184|    0|   0|  0|  0:00:00|  0:00:02|
| Clean    | 11|     0|     0|   0|    0|  179|    0|   0|   |  0:00:00|  0:00:02|
| Clean    | 12|     0|     0|   1|    0|  178|    0|   0|   |  0:00:00|  0:00:02|
| Clean    | 13|     0|     0|   0|    0|  176|    0|   0|   |  0:00:00|  0:00:02|
| Clean    | 14|     0|     0|   0|    0|  176|    0|   0|   |  0:00:01|  0:00:03|
```

要点：

- **Fanout 是第 1 个 pass**，一次就把 177 条连接变成“已扇出、待布线”，同时放了 173 个孔。
- **Route 的冲突单调下降**：474 → 229 → 162 → 36 → 1 → 0。这就是协商式重布的收敛曲线。
- 第 4 pass 出现 `Fail 1`，第 9/12 pass 各出现 `Fail 1`——clean 阶段也会失败一次再继续，不是“一次成功”。
- `Red.%` 是每轮相对上一轮的冲突削减比例（54/29/76/97/100）。
- 最终 100% 连通、176 vias、`Ratio Actual/Manhattan = 1.0889`、总 CPU 3 s。

## 结果 2：文件级时间线（毫秒）

`run5/trace/timeline.csv`，关键行：

| ms | 事件 | 含义 |
|---|---|---|
| 12 | process_start | 进程启动 |
| 1142 | `trace_monitor.sts` 创建后立即删除 | 载入设计时的临时状态探测 |
| 1144 | `11211413.did` 创建 | 运行清单写入 |
| 1321 | 产品对话框确认 | 授权选择 |
| 1404 | `trace_monitor.sts` 创建 | do 文件开始执行 |
| 1746 | 连续写 `trace_monitor.sts` | pass 循环开始 |
| 1868 | `best.wir` 第 1 次写 | Fanout 后首次保存“历史最优” |
| 2484 / 2801 / 3173 / 3381 / 3467 | `best.wir` 继续写 | 每一轮有改进的 Route pass |
| 3800 / 4038 / 4196 / 4531 / 4748 / 4989 / 5224 | `best.wir` 继续写 | Clean 阶段的逐步改进 |
| 5297 | `trace_final.rte` 创建 | 写最终走线文件 |
| 5304 | `trace_final.sts` 创建 | 写最终报告 |
| 5352 | process_exit | 退出 |

`best.wir` 共被写 **13 次**（CSV 里 26 行，因为一次写入会同时触发 Created/Changed 两个事件），而 pass 表有 **14 行**——少的那一次最可能对应唯一一行全 0 变化的 `Route 10`，即没有改进就没有落盘。这正好反证了 `bestsave` 的语义：**只在结果变好时保存**。

## 结果 3：映射回组件

| 观察到的 pass | 对应内部组件（来自 `apr.exe` 符号） |
|---|---|
| `Fanout` | `CViaMaker`（`_bga_via_maker` / `_die_via_maker` / `_bundle_maker`）、`CViaProbe` |
| `Route` 的冲突统计 | `CDynamicGuide::conflict_manager`（overcapacity / cross / detour） |
| `Route` 的层选择 | `CRouteAssigner::_layerRoute` |
| `Route` 的几何 | `CTriangleRouter`（`CTriangleEdge` + `a_star_search`） |
| `Route` 的推挤 | `CPusher` |
| `Clean` 的 via 递减 | cleanup pass + `CViaAdjustor`（penalty area 合法化） |
| `best.wir` 的 13 次写入 | `bestsave` 检查点机制 |

## 能看到 / 看不到

**能看到（本次已做到）**

- 阶段顺序与每个 pass 的指标（冲突、未布通、过孔、CPU 时间）；
- pass 的时间边界（毫秒级，来自状态文件与 `best.wir` 的写入）；
- 路由器自己记录的运行参数（`.did` 里有完整 do 文件回显和 `select_product`）。

**看不到（需要再上一层工具）**

- 函数级调用栈。`apr.exe` 只有 RTTI 名、没有 PDB，pass 报告也不会写类名。
- 想拿到 `CCommand::GetCurrentPass → CGuide → CRouteAssigner → CTriangleRouter → CPusher` 的实际调用，需要：
  1. 用 Ghidra 找到 `.?AVCCommand@@` 的 RTTI → vtable → 虚函数地址；
  2. 在 `CCommand::BatchDo` 或 pass 入口下断点（WinDbg TTD / x64dbg / Frida）；
  3. 记录 (时间, 函数, 参数)，再与本文的 pass 表对齐。

## 复现

```powershell
# 一次性准备
Copy-Item "D:\software\Cadence\SPB_25.1\share\specctra\tutorial\ar2u\lesson1.dsn" .\work\lesson1.dsn
Copy-Item .\trace.do .\work\trace.do

# 跑一次并抓时间线（自动点产品对话框）
.\run_trace.ps1 -WorkDir .\work -TimeoutSec 90
```

若产品名不同，改 `-ItemPrefix`；`win32_select.ps1 -ListOnly` 可以先看对话框里的实际条目。

## 使用边界

- 本目录只作**一次性行为参考**：不进入 CI、不作为交付物、不作为任何算子的运行时依赖。
- 记录的是**行为**（阶段顺序、指标、文件时序），不含反编译代码、内部符号表或产品资源。
- 复现脚本硬编码了本机安装路径和产品名，属于一次性实验工具，不要复制进正式仓库。
- 若要发表，请用开源后端（FreeRouting / KiCad PNS / OpenROAD / tscircuit）在开源板上复现同类曲线；这里的数字只作私有校准，不作为可复现实验结果。
