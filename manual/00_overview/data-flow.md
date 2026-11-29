# 数据流与接口链

## 1. 原理图到 PCB

```text
Capture .opj/.dsn
  ├─ ERC → 修正连接/端口
  ├─ Create Netlist → pstxnet.dat / pstxprt.dat / pstchip.dat
  ├─ BOM → 物料/装配
  └─ cross-probe ↔ Allegro .brd
```

**输入契约**：器件必须有可解析的封装名；网络名、差分对命名和电源网络要稳定。**输出契约**：网表目录和 BOM 字段必须一起保留，否则 PCB 端无法追溯。

## 2. PCB 到 Router 再回到 PCB

```text
.brd --Export DSN--> .dsn --fanout/route/clean--> .rte/.ses
      ▲                                             │
      └────────────── Import/ECO 回灌 ◄──────────────┘
```

Router 的回灌会改变走线、过孔和层；回灌后必须重新更新 DRC、检查网络连接和制造层映射。

## 3. PCB 到制造

```text
.brd
 ├─ artwork  → 每层 .art（Gerber）
 ├─ nctape   → .drl（Excellon）
 ├─ ipc2581_out → IPC-2581 XML
 ├─ ipc356_out  → .ipc 测试网表
 ├─ pdf_out     → 装配 PDF
 ├─ idx_out     → .idx 机械交换
 ├─ step_out    → STEP
 └─ brd2dml     → .dml（Sigrity）
```

## 4. PCB 到 SI/PI

```text
.brd --brd2dml--> .dml ─┐
叠层/材料/模型 ──────────┼─► Aurora Design Setup → 分析工作流 → 报告/模型
IBIS/S 参数/负载 ───────┘
```

DML 只是模型容器，不能替代材料、叠层、端口、激励和边界条件。没有这些 setup，工作流只能打开，不能得到有意义的结果。

## 5. 自动化数据流

```text
AI/批处理
  ├─ CLI 子进程：输入副本 → stdout/stderr → 产物 → 退出码
  ├─ GUI 自动化：窗口标题/控件树 → 选择产品 → 发送命令 → 截图/日志
  └─ SKILL TCP：helper → TCP → 常驻 GUI → dbid/属性/修改
```

每条链都要保留输入副本、版本、产品档位、命令、时间、日志和产物哈希。只保留最后一张图不足以复现。
