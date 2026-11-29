# 架构与产品线

## 一条主线，两个入口层

```text
原理图/网表
  Capture / Capture CIS
        │  netlist / BOM / cross-probe
        ▼
板级数据库 .brd ──────► Allegro PCB Editor（布局/约束/布线/铜皮/DRC）
        │                         │
        │                         ├─► Allegro PCB Router（DSN → RTE/SES）
        │                         ├─► 制造 CLI（Gerber/钻孔/IPC/PDF/IDX）
        │                         └─► SKILL / TCP 桥
        │
        ├─► Sigrity（DML/S 参数/IBIS/PDN/热）
        └─► APD/SiP（.mcm/.sip，封装对象模型）
```

## 共享基础

| 共享层 | 作用 |
|---|---|
| Allegro 数据库 | `.brd/.mcm/.sip` 的对象、层、网络、约束和 DRC |
| Constraint Manager | 间距、物理、电气、差分、等长、区域规则 |
| SKILL | `axl*` 对象访问、事务、查询、修改、报表 |
| 启动器 | 按 license 产品档位启动不同能力集 |
| 交换格式 | DSN、RTE、SES、IPC-2581、IPC-356、IDX、STEP、DML、XML |
| 免签出 CLI | `artwork`、`nctape`、`extracta`、`ipc2581_out` 等 |

## 三条实现线

| 线 | 典型入口 | 正常输入 | 正常输出 |
|---|---|---|---|
| 原理图/仿真 | Capture、PSpice | `.opj/.dsn`、模型、网表 | 网表、BOM、波形、报告 |
| 板级实现 | Allegro PCB Editor、Router | `.brd`、网表、规则、DSN | 更新后的 `.brd`、制造包 |
| 封装/分析 | APD/SiP、Sigrity | `.mcm/.sip`、DML、IBIS、叠层 | 封装/基板、S 参数、眼图、PDN/热报告 |

## 为什么“全家桶”不能按一个程序理解

同一个 `allegro.exe` 会根据产品档位呈现 PCB Editor、APD 或 Aurora 的部分能力；`apd.exe`、`aurora.exe`、`SystemSI.exe` 很多只是启动器壳，真正的引擎和对象模型仍由 Allegro/共享库提供。所以文档把“启动器”“产品档位”“实际引擎”“输入设计类型”分开写。
