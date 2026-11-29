# 自动布线演示

目标：用程序（而不是鼠标）让 Allegro 连续给多块板布线。

## 组成

| 文件 | 作用 |
|---|---|
| `../../pcb-editor/02_SKILL/bridge/allegro_bridge.il` | SKILL 侧桥接，`ipcBeginProcess` 起 helper |
| `../../pcb-editor/02_SKILL/bridge/bridge_helper.py` | 持有 TCP 9030，转发到 SKILL |
| `../../pcb-editor/02_SKILL/bridge/cdx_route.il` | 布线器：按网络把引脚连成 L 形走线 |
| `../../pcb-editor/02_SKILL/bridge/run_boards.ps1` | 批量驱动：启动 → 桥接 → 布线 → 存盘 → 截图 |
| `work/` | 待布线的板（副本，原件不动） |
| `out/` | 截图与结果 JSON |

## 实测结果

**board0_smoke（25.1 格式，cds_routed 副本）** —— 全自动跑通，24 秒：

```
route: (nets 103 segments 103 pins 636)
status: done
```

`out/board0_smoke.png` 里黄色密集走线就是这次程序新加的 103 条。文件从 846 KB 增至约 1.2 MB。

## 三块样本为什么没跑成

三块 17.x 样本（fault-detector / halfadd / fulladd）卡在两点：

1. **产品选择对话框**：每次启动都弹，且 `SendKeys` 送不进这个 Qt 对话框（必须真实点击）。
   勾选 "Use as default" 在当前环境中没有持久化。
2. **格式升级确认框**：17.x 板打开时还会多弹一次"是否升级"，同样需要点击。

另外 `fulladd.brd` / `halfadd.brd` 是**设计复用（design reuse）**示例：顶层没有几何，
所有 `pin->xy` 都是 `(0.0 0.0)`，即使布线成功也只会得到零长度线段，画布仍是空的。
这类板必须连同它的复用模块目录一起打开。

## 怎么跑通你自己的板

1. 先把板子用 25.1 打开并保存一次（消除升级提示）。
2. 启动时手动选一次产品（或确认 "Use as default" 生效）。
3. 其余全自动：

```powershell
.\run_boards.ps1 -Boards "D:\b1.brd","D:\b2.brd","D:\b3.brd"
```

脚本每块板都会：启动 → 等窗口 → 载入桥接 → `cdxRouteBoard` → `save` → 截图 → 关闭。

## 布线器是什么水平

不是 DRC 感知的商用布线器，是**几何连通**：

- 每个网络取前两个引脚，画直连或 L 形线；
- 单层（`ETCH/TOP`），不打过孔，不避让；
- 结果必然有 DRC 错误，用途是证明"程序能连续改写设计并落盘"，不是产出可制造板。

要做真正的自动布线，入口是 `tools\bin\32bit\specctra.exe`（Allegro PCB Router 25.1）。
本机有 `Allegro PCB Router 6U` 授权，且支持 `-do <file> -quit` 批处理；一次完整运行的
pass 序列与时间线见 [../specctra-trace/RESULTS.md](../specctra-trace/RESULTS.md)。
`tools\bin\apr.exe` 是同一引擎的 GUI 入口。
