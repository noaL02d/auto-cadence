# Allegro X 布线组件调用时序拆解 & PCB Harness 算子设计参考

> 口径：以下结论来自本机 SPB 25.1 安装目录中随产品发布的文件，以及 `apr.exe` 的只读结构分析。
> 标注 `[实测]` 的是直接读到的文件/字符串；标注 `[推断]` 的是从命名与调用关系推出的语义，需再做行为验证。
> 全程不修改、不绕过 license 校验。

## 0. 结论先行

1. **Allegro 的布线是一条编译流水线，不是一个算法。** 顺序是：约束库 → 全局 guide → 层/网络分配 → 连续空间详布 → push → 冲突结算 → rip-up 迭代 → 清理 → 等长 → 铜皮。LLM 应站在“阶段调度 + 策略/预算”这一层，几何全部下沉给确定性求解器。
2. **编排层最便宜、也最值钱。** 菜单顺序、命令名、`.do` 脚本、未 strip 的 C++ 符号，这四样基本就能还原架构；几何内核不必碰。
3. **fanout 必须前置，bundle 是独立阶段，clean 是多轮，center/spread/miter 是后处理。** 这四条是从官方 14 步 Autoroute 菜单和 `alternat.do` 直接读出来的。
4. **全局与详布之间用一个叫 `guide` 的中间表示隔开。** 这正是 LLM 该输出的粒度：拓扑 + 层 + 走廊，而不是坐标。
5. **对你的 harness：五层算子（感知/规划/执行/验证/控制），LLM 只暴露 8–12 个控制动词；每个阶段一个事务，带门禁、指标与 best-so-far 回滚。**

---

## 1. 逆向这类 EDA 程序：六级阶梯

对 Cadence 这种 15 MB 级 C++/Qt 单体程序，收益最高的顺序恰好是从“最像文档”往“最像二进制”走。前三级通常就能拿到 80% 的架构信息。

| 级别 | 手段 | 典型产出 | 成本 | 本案用法 |
|---|---|---|---|---|
| L0 文档考古 | 随产品发布的 `.tgf` 帮助索引、`share/pcb/batchhelp/*.txt`、`readme.txt`、错误串 | 命令词表、菜单顺序、约束属性名 | 极低 | `doc/algcmdref/algcmdref.tgf` 给出 2102 条命令；`doc/specctra/specctra.tgf` 给出路由器的 14 步菜单 |
| L1 公开接口 | SKILL/`axl*`、DSN/SES、IPC-2581、ODB++、`.do`/`.scr` | 对象模型、合法操作集、批处理语义 | 低 | 861 个 `axl*`；`share/specctra/tutorial/*.do` 是可直接执行的布线程序 |
| L2 行为录制 | journal/script 录制、命令日志、`.scr` 回放 | 人类操作的机器可读序列 | 低 | 录一遍“手工布一根线”，得到的就是算子调用轨迹 |
| L3 动态观测 | Procmon、API Monitor、ETW/WPA、x64dbg、WinDbg TTD | 调用时序、模块边界、临时文件协议 | 中 | 用 TTD 回放一次 autoroute，在 pass 开始时看调用栈 |
| L4 静态结构 | RTTI/修饰名、导入表、字符串、vtable、PDB 路径 | 类图、枚举、职责划分 | 中 | `apr.exe` 带完整 MSVC 修饰名，等于一份设计文档 |
| L5 差分验证 | 参数扫描、版本 diff（Diaphora/BinDiff）、输出 diff | 参数语义、版本行为变化 | 高 | 改 `route_strategy`/pass 预算，diff `Route Pass Report` |

### 1.1 本案最关键的一招：读未 strip 的 RTTI

`apr.exe` 里能直接读到 `.?AVCCommand@@`、`.?AVCTriangleRouter@@`、`.?AVCPusher@@`、`W4_pass_strategy` 这类名字。它们给出三样东西：

- **类名 = 组件边界**（`CCommand` / `CGuide` / `CRouteAssigner` / `CTriangleRouter` / `CPusher` / `CViaMaker`）；
- **方法名 = 职责**（`GetCurrentPass`、`SetRipRerouteStopCriteriononConflicts`、`SetDetourRatio`）；
- **枚举名 = 参数空间**（`pass_strategy`、`route_strategy`、`conflict_level`、`cost_function`）。

对 Windows C++ 程序，工具链是：`dumpbin /imports /exports` → `llvm-undname` / `undname` → Ghidra 或 IDA 做交叉引用 → x64dbg/TTD 验证调用方向。

### 1.2 一个被低估的入口：批处理语言就是可执行规格

`tools/bin/gloss.exe`、`zrouter.exe`、`ncroute.exe` 都只有 20 KB，且都加载 `allegro_batch_sh64.dll` `[实测]`。它们是同一个批处理引擎的“命令别名壳”。这说明：

> Allegro 里的“组件”更多是**命令**，不是独立进程；一个引擎按名字分发。

这直接支持你的算子设计：**算子 = 带前置/后置条件的命令**，而不是一套微服务。

### 1.3 边界

只做互操作与观测：读文档、录脚本、看符号、跑公开接口。不 patch license、不做激活、不分发二进制。上面所有手法都不需要触碰校验逻辑。

### 1.4 工具清单

| 目的 | 工具 | 备注 |
|---|---|---|
| 反编译/交叉引用 | IDA Pro、Ghidra（免费、可 headless 脚本）、Binary Ninja、rizin/Cutter | Ghidra 足够应付大部分“看调用关系” |
| 符号还原 | `dumpbin /symbols`、`llvm-undname`、`undname`、DIA SDK | MSVC 修饰名先 demangle 再搜 |
| 动态调试 | x64dbg、WinDbg + **TTD**（时间旅行调试） | TTD 能回放一次 autoroute，再倒着找调用栈 |
| API/IO 观测 | API Monitor、Process Monitor | 看临时文件、管道、注册表的先后顺序 |
| 性能/调用采样 | ETW + WPA | 看各模块 CPU 占比，判断哪个阶段最重 |
| 运行时 hook | Frida、Detours/MinHook | 按 RVA hook 命令分发器，记录 (命令, 参数, 时间) |
| 版本 diff | Diaphora、BinDiff | 比 24.x 与 25.x 的布线行为变化 |
| Qt 界面 | GammaRay、Accessibility Insights、`pywinauto`(uia) | 解决“Qt 对话框 SendKeys 进不去”的问题 |
| 结构/依赖 | CFF Explorer、Dependencies、`dumpbin /imports` | 找真正干活的 DLL |

### 1.5 两日打法（如果只想快速拿到架构）

1. **上午**：把所有 `.tgf` 和 `batchhelp/*.txt` 里的命令名抽出来，按前缀聚类（`autoroute_*`、`bundle_*`、`route_*`、`gloss_*`）。得到词表。
2. **下午**：在 GUI 里手工做一次“扇出 → 布一根线 → gloss → 等长”，同时开 script 录制，得到命令序列；与 `.do` 教程脚本对照。
3. **第二天上午**：对主二进制跑修饰名提取，按 `C*` 类名聚类，画出组件表；重点找带 `pass`、`cost`、`conflict`、`guide` 的类。
4. **第二天下午**：用 Procmon/API Monitor 跑一次完整 autoroute，记录阶段边界与临时文件；把“命令序列”和“类调用”对齐，形成一页时序图。

这套流程不需要反编译几何内核，就能拿到“什么时候调什么”的 80%。

### 1.6 值得读的开源参照物

逆向 Allegro 给的是“商业工具怎么分工”，读开源实现给的是“这些分工怎么落地”。四个最值得对照的：

| 项目 | 对应到本文哪一层 | 为什么值得读 |
|---|---|---|
| FreeRouting（Java，GPL） | 全局 + 详布 + rip-up | 直接吃 DSN/SES，架构上就是 SPECCTRA 的开源镜像；`BoardHandling` / `AutorouteEngine` 的分层很清楚 |
| KiCad PNS Router（C++，GPL） | `CPusher` 那一层 | 开源里最完整的 push-and-shove 实现，`PNS::ROUTER` / `SHOVE` 的状态机可以直接借鉴 |
| OpenROAD FastRoute + TritonRoute | 全局/详布的协商式两段架构 | 教科书级的“全局容量分配 → 详布合法化”，与 Allegro 的 guide/详布分工同构 |
| tscircuit autorouting | 你已经用过的后端 | 容量阈值、phase 分组这些“实现细节泄漏”都踩过，适合做基线 |

读法建议：先看它们的**主循环**（谁调用谁、什么时候停），再看**代价函数**，最后才看几何数据结构。顺序反了容易陷进细节。

---

## 2. Allegro 布线的三层结构

### 2.1 L1：产品级阶段（用户/脚本看到的顺序）

`doc/specctra/specctra.tgf` 的 Autoroute 菜单 `[实测]`，顺序即阶段：

| # | 菜单项 | 作用 | 失败时人会怎么做 |
|---|---|---|---|
| 0 | `Autoroute_Setup` | 策略、代价、排序、栅格、层选择 | 改策略重跑 |
| 1 | `Pre_Route_Fanout` | 细间距/BGA 逃逸 | 换 via pattern、换层、回布局 |
| 2 | `Pre_Route_Seed_Vias` | 预置过孔 | 调整 via 预算 |
| 3 | `Pre_Route_Wirebonds` | 键合线（封装/SiP） | — |
| 4 | `Pre_Route_Bus_Routing` | 总线/成组布线 | 拆 bundle、换通道 |
| 5 | `Route` | 主布线（多 pass） | rip-up、加预算 |
| 6 | `Clean` | 去冗余线/孔 | 多轮 clean |
| 7 | `Post_Route_Critic` | 临界线修复 | 局部重布 |
| 8 | `Post_Route_Shield` | 包地/屏蔽 | 改间距 |
| 9 | `Post_Route_Filter_Routing` | 走线筛选/优化 | — |
| 10 | `Post_Route_Center_Wires` | 走线居中 | — |
| 11 | `Post_Route_Spread_Wires` | 拉开并行线 | — |
| 12 | `Post_Route_Testpoints` | 测试点 | 加空间 |
| 13 | `Post_Route_Miter_Corners` | 45° 倒角 | — |

官方教程脚本 `share/specctra/tutorial/alternat.do` `[实测]` 是上面顺序的一个最小实例：

```text
bestsave on $\altbest.wir      # 保留历史最优 → 事务/回滚
status_file $\altroute.sts     # 每 pass 的指标落盘
unit mil
rule pcb (clearance 7 (type wire_wire))
rule pcb (width 7)
grid smart (via 1)(wire 1)
bus diagonal                   # 总线阶段
fanout 5                       # 扇出阶段
route 25                       # 第一轮布线（25 pass）
clean 2                        # 清理
route 50 16                    # 加码再布（50 为 pass 预算，16 的语义本地文档未展开）
clean 4
write routes $\altfinal.rte
report status $\altfinal.sts
```

对照 `basic.do` 只有一句 `smart_route` `[实测]`——**同一个引擎同时提供“宏算子”和“微算子”两套 API**。这是你该抄的第一条产品设计：给 agent 一个 `run.pipeline`，也给控制器一组可分步调用的阶段算子。

### 2.2 L2：编辑器算子（单步、可组合）

`doc/algcmdref/algcmdref.tgf` 共 2102 条命令 `[实测]`，布线相关的核心集合：

| 类别 | 命令 |
|---|---|
| 规划 | `assign_route_layer` `route_priority` `layer_priority` `layer_estimation` |
| 扇出 | `create_fanout` `fanout_by_pick` `mark_fanout` `unmark_fanout` `copy_fanout` |
| 布线 | `auto_route` `custom_route` `zrouter` `route_by_pick` `aibt_routetrunk` |
| 推挤/滑动 | `slide` `flow_slide` `flow_via_insert` `flow_via_move` `flow_via_delete` |
| 平滑 | `gloss` `gloss_execute` `gloss_area_*` `compress_route` |
| 等长 | `delay_tune` `phase_tune` `detune` `detune_phase` `detune_timing` |
| 成组 | `bundle_create` `bundle_edit` `bundle_split` `bundle_import` `autobundle` `ratbundle` `xratbundle` `rplan_bundled_*` |
| 过孔 | `via_array` `thermal_via` `add_via_structure` `redefine_via_structure` `replace_via_with_via_structure` |
| 引脚交换 | `swap_pins` `symed_swap_pins` `pop_swap_pin_assignment` |
| 铜皮 | `shape_*` `shape_void_*` `shape_operations_*` `shape_to_cline` |
| 检查 | `drc_update` `batch_drc` `display_drc` `waive_drc` |

这批名字本身回答了一个问题：**“布线”在商业工具里被拆成了 40+ 个可单独调用的算子**，而不是一个 `route()`。

### 2.3 L3：引擎内部组件（`apr.exe` 符号 `[实测]`）

| 组件 | 角色 | 关键符号 |
|---|---|---|
| `CCommand` | pass/stage 调度器 | `GetCurrentPass` `SetStageCounterLimit` `SetPassFlag(pass_strategy)` `SetRipRerouteStopCriteriononConflicts` `SetOCMaxPass` |
| `CGuide` / `CDynamicGuide` | 全局布线图（guide）+ 冲突账本 | `pop_guide` `conflict_manager` `_overcapacity_count` `_detour_ratio` `_wire_cross_count` `_dark_overcapacity_count` |
| `CRouteAssigner` | 网络/层分配与可布性统计 | `_layerRoute` `unconnected_guide_count` `invalid_sink_routing` `_obstacle_shape` |
| `CTriangleRouter` | 连续空间详布（三角剖分 + A*）`[推断]` | `CTriangleEdge` `visit_octagon_position` `a_star_search` `split_multipin_net_router` `_route_stage` |
| `CPusher` | push / shove | `CPusher` `CPushUndoRedoInfo` `SetPushGap` `SetPushAwayFromPreroutesFlag` |
| `CViaMaker` / `CViaProbe` / `CViaAdjustor` | 过孔生成、选择、合法化 | `_bga_via_maker` `_die_via_maker` `_bundle_maker` `penalty_area` `octagon_buffer` |
| `CBundle` / `CBundleRouter` / `CPairBundleRouter` | 成组/差分对布线 | `guide_bundle` `bundle_attachment_factor` `bundle_template_factor` `match_via_record` |
| `CTemplateRouter` | 模板布线（BGA 逃逸等） | `CTemplateRouter` `template_bundle_info` |
| `cost_strategy` | 代价函数组合 | `base_function` `step_function` `segmoid_function` `fibonacci_function` `cost_factor` |

数据流可以还原成这样：

```text
约束库 ──► guide 生成 ──► 层/网络分配 ──► 三角剖分详布 ──► push ──► 冲突结算
             ▲                                                      │
             └──────────────── rip-up / 重分配 ◄────────────────────┘
```

注意两个细节，说明它确实是“有记忆的搜索”而不是贪心：

- `SetPassCostDenominator` / `SetPassCostFlag` / `clear_pass_record`：每次 pass 会改代价；
- `Route Pass Report` 的字段包含 `Pass / Over Congestion / Cross / Unconnects / Completion / Layer Completion / Time` `[实测]`：pass 级指标被显式记录，用于停止与回退。

---

## 3. 四个值得直接照抄的机制

### 3.1 guide 是全局与详布之间的契约

全局规划只产出“哪条网走哪条走廊、在哪层、大致经过哪些点”，详布再把它变成连续几何。中间表示就是 guide。

对你的 harness，这意味着：

- **LLM 输出 guide，不输出坐标。** 一个 guide 大约就是 `{net, layer_seq, waypoints[], corridor_width}`；
- 详布器对 guide 的实现有自由度，失败时返回“哪一段不可实现”，而不是整条重来；
- 这让“重规划”变便宜：改的是几十个 guide，不是几千个线段。

### 3.2 cost 与 conflict 是显式对象

`cost_strategy` 与 `conflict_manager` 都是独立组件，指标包括 over-capacity、cross、wire-cross、detour ratio。代价函数还分 `step/segmoid/fibonacci` 几种形状 `[推断：用于不同阶段的平滑/惩罚策略]`。

照抄方式：**代价不是硬编码在 A* 里，而是一组可配置项**：

```text
cost = w_len*length + w_via*vias + w_cong*overcapacity
     + w_cross*crossings + w_detour*detour_ratio
     + w_layer*layer_penalty + w_bundle*attachment_error
```

LLM 只改 `w_*` 和预算，不改几何。这与 Allegro 把 `Rules_Costs` 放在 Setup 阶段一致。

### 3.3 pass 有明确的停止与回退

`max_pass`、`additional_recheck_pass`、`any_angle_pass`、`SetOCMaxPass`、`bestsave` 一起构成：

- 预算上限；
- 每轮记录指标；
- 保留历史最优（`bestsave on`）；
- 指标不再改善就停。

你的控制器必须有同样三件套：**budget / metric trace / best-so-far checkpoint**。否则 LLM 会在死循环里烧 token。

### 3.4 bundle 是一等公民

Allegro 有 `bundle_create/edit/split/import`、`autobundle`、`rplan_bundled_*`，引擎里还有 `CBundleRouter`、`CPairBundleRouter` 和 `bundle_attachment_factor`。这说明“成组走线”不是后处理技巧，而是**规划阶段的对象**。

对 PCB harness 尤其重要：harness 的本质就是“一组有共同走向和间距要求的网”。bundle 应该是你 DSL 的核心原语之一，而不是把网一条条喂给路由器。

---

## 4. 什么时候让 LLM 调用组件

### 4.1 决策权分层

| 决策 | LLM | 确定性求解器 | 验证器 |
|---|---|---|---|
| 哪些网属于同一个接口/总线 | **✔ 语义判断** | 提供候选分组 | — |
| 布线顺序、策略、预算 | **✔ 选择与分配** | 生成候选与代价估计 | — |
| 层方向、通道分配 | 可选策略 | **✔** | — |
| 具体坐标、拐点、过孔位置 | ✘ | **✔** | — |
| 冲突时 relax / reroute / 拆 bundle / 问人 | **✔** | 提供热点与代价 | — |
| 是否合规 | ✘ | — | **✔ 权威** |

一条实用判据：

> 能在 10 ms 内用确定性代码判定的事，不问 LLM；需要跨上千个对象做语义权衡的事，交给 LLM。

### 4.2 LLM 的四个介入点

1. **阶段切换（go / no-go）**：例如“fanout 失败率高，是否回布局”。
2. **策略与预算**：排序策略、层策略、bundle 划分、via 预算、pass 上限。
3. **冲突取舍**：拥塞热点是加层、拆 bundle、放宽间距，还是交给人。
4. **语义分组**：从原理图/命名/接口语义判断“这 16 根是一组”。

### 4.3 三个阶段协议（照抄 Allegro 的“门禁”）

| 阶段 | 进入条件 | 门禁（gate） | 不通过时 |
|---|---|---|---|
| P0 约束编译 | 网表/布局/规则变更 | 规则无自相矛盾（线宽 ≤ 焊盘、间距 ≤ 通道） | 问人 / 标注冲突 |
| P1 可行性 | 布局冻结 | 逃逸可行；预估拥塞 < 阈值 | **回布局**，不要开始布线 |
| P2 fanout | 有细间距/BGA | 每个引脚都有逃逸；via 数在预算内 | 换 pattern / 换层 / 问人 |
| P3 全局规划 | fanout 完成 | 每条网有 guide；超容量边低于阈值 | 重排/换层/拆 bundle |
| P4 详布 | guide 就绪 | 连通率、DRC 违规在预算内 | 邻域 rip-up 重试 |
| P5 协商 | 仍有未布通 | 未布通 = 0 且超容量 = 0 | 预算耗尽 → 带热点升级给 LLM |
| P6 清理 | 100% 连通 | gloss/center/spread 后 DRC 仍干净 | 回滚该步 |
| P7 等长 | 有长度/相位约束 | 组内偏差在容差内 | 回 P3 补空间 |
| P8 铜皮 | 布线稳定 | 无孤岛、关键网下方参考面完整 | 调整 pour/void |
| P9 签核 | 以上全过 | DRC / 连接 / 长度 / 阻抗 / DFM 全过 | 按违规类型分派回对应阶段 |

```text
netlist + stackup + rules
        │
   [P0 约束编译] ──► 规则冲突 ──► human
        │
   [P1 可行性] ──► 逃逸/通道不可行 ──► back to placement
        │
   [P2 fanout] ──► 失败 ──► 换 pattern/层 ──► human
        │
   [P3 全局规划]  guide = (net, corridor, layer_seq)
        │
   [P4 详布] ◄──► [P5 协商迭代]   rip-up + history cost
        │
   [P6 清理] gloss / center / spread / via-min
        │
   [P7 等长] accordion / phase tune
        │
   [P8 铜皮]
        │
   [P9 签核]
```

### 4.4 LLM 看到的状态应该长什么样

不要给几何，给“压缩后的可决策状态”。建议控制在 1–2k token：

```json
{
  "board": {"layers": 6, "thickness_mm": 1.6, "min_width_mm": 0.1},
  "nets": {"total": 412, "routed": 0, "critical": 37, "diff_pairs": 14},
  "fanout": {"components_needing": 6, "failed_pins": 3, "est_vias": 188},
  "congestion": {"L1": 0.82, "L2": 0.31, "L3": 0.27, "L4": 0.44},
  "hotspots": [
    {"bbox": [12.0, 8.0, 28.0, 19.0], "layer": "L1", "over_capacity": 11}
  ],
  "blocked": [
    {"net": "DDR_DQ7", "reason": "escape", "pin": "U3.A12"},
    {"net": "PCIE_TX0_P", "reason": "length_window", "deficit_mm": 6.4}
  ],
  "budget": {"passes_used": 12, "passes_max": 40, "seconds_used": 93},
  "candidates": [
    {"action": "replan_layers", "est_gain": 0.18, "cost": "medium"},
    {"action": "split_bundle(DDR_DQ)", "est_gain": 0.07, "cost": "low"},
    {"action": "increase_via_budget(+40)", "est_gain": 0.11, "cost": "low"}
  ]
}
```

关键是最后一项 `candidates`：**求解器先算好“可行动作 + 预估收益 + 代价”，LLM 只做选择**。这比让 LLM 凭空想下一步稳得多，也把它的输出限制在有限动作空间里。

### 4.5 LLM 的动词表（建议 10 个以内）

| 动词 | 含义 | 典型参数 |
|---|---|---|
| `get_state` | 拉取压缩状态 | scope |
| `plan` | 重做规划 | strategy, weights, budget |
| `execute` | 执行某阶段 | phase, scope, budget |
| `repair` | 局部修复 | scope, kind（ripup/shove/reroute） |
| `tune` | 等长/相位 | scope, target |
| `verify` | 跑检查 | checks[] |
| `rollback` | 回滚到检查点 | checkpoint_id |
| `commit` | 固化当前结果 | — |
| `relax` | 放宽约束（需人批） | constraint, delta |
| `escalate` | 升级给人 | reason, evidence |

内部可以有 30 个算子，但 LLM 只看到这 10 个动词。这与 Allegro “菜单 14 项、引擎几十个类”的比例一致。

---

## 5. 该设计哪些组件

### 5.1 五层算子

| 层 | 职责 | 是否让 LLM 直接调 |
|---|---|---|
| 感知 | 读设计、量拥塞、算逃逸可行性、算长度缺口 | 只读，可随时调 |
| 规划 | 排序、层分配、bundle 划分、通道分配、等长空间预留 | 通过 `plan` 间接调 |
| 执行 | A*、bundle 铺开、过孔插入、推挤、rip-up、等长、gloss | 不直接调，由控制器编排 |
| 验证 | 连接性、DRC、长度/相位、阻抗、参考面、DFM | 不直接调，门禁调用 |
| 控制 | 阶段机、预算、事务、回滚、升级 | LLM 的主要接口 |

### 5.2 执行层算子清单（建议首批实现）

| 算子 | 作用 | 关键输入 | 失败模式 |
|---|---|---|---|
| `exec.fanout` | BGA/细间距逃逸 | component, pattern, via_budget | 通道不足、via 冲突 |
| `exec.route_net` | 单网 A*/可见图 | net, guide, width, layer | 无路、DRC 冲突 |
| `exec.route_multipin` | 多引脚树 | net, pins, topology | Steiner 点不可达 |
| `exec.route_bundle` | 成组铺开 | bundle, guide, pitch | 拐角处间距崩塌 |
| `exec.route_diffpair` | 耦合差分对 | pair, gap, layer | 相位/间距超差 |
| `exec.via_insert` | 选孔/放孔 | net, layer_pair, padstack_set | 无合法 padstack |
| `exec.via_legalize` | 移孔合法化 | vias, penalty_areas | 邻域无空位 |
| `exec.shove` | 推挤已有线 | scope, max_push | 推挤雪崩 |
| `exec.ripup` | 拆除邻域 | scope, radius | 拆得过多 |
| `exec.tune_accordion` | 蛇形等长 | net, target_len, region | 预留空间不足 |
| `exec.tune_phase` | 差分相位 | pair, target_skew | 空间不足 |
| `exec.gloss` | 合并/45°/倒角 | scope | 改动后 DRC 回归 |
| `exec.center` | 焊盘间居中 | scope | 通道过窄 |
| `exec.spread` | 拉开并行线 | scope, min_gap | 空间不足 |
| `exec.pour` / `exec.void` | 铜皮/挖空 | region, net, clearance | 孤岛、热焊盘不足 |
| `exec.testpoint` | 测试点 | net, side, grid | 无落点 |

### 5.3 验证层（必须独立于执行层）

`verify.connectivity`、`verify.drc`、`verify.length_skew`、`verify.impedance`、`verify.return_path`、`verify.dfm`。

原则：**执行器说自己成功不算成功，只有验证器说了算。** 你们在 tscircuit 上已经踩过“keepout 声明成功但布线直接穿过”的坑，这条是同一个教训。

---

## 6. 启发式算法：按投入产出排序

### H1 逃逸布线（最高优先级）

逃逸失败在后面无法补救。做法：

- 按 pitch 与环号给引脚分类；
- 用 pattern 库（dogbone、via-in-pad、staggered、spiral）生成候选；
- 把“引脚 → 逃逸通道”建成最小费用二分匹配，代价 = 过孔数 + 绕行 + 层冲突。

Allegro 的 `CViaMaker::_bga_via_maker`、`spiral_pattern`、`stagger_pattern`、`stairstep_pattern` 就是这套东西。

### H2 网络排序

```text
score = w1*criticality + w2*(1/slack) + w3*difficulty + w4*length_sensitivity
```

先生成候选顺序，再让控制器在 2–3 个顺序里试跑小预算。Allegro 把 `Rules_Sorting` 放在 Setup，并在引擎里有 `SetSortStrategy` / `SetGuideSortStrategy`，说明排序是**一等参数**，不是实现细节。

### H3 层方向与层分配

- 相邻信号层方向正交（H/V）；
- 高速网贴近参考平面；
- 差分对同层同对；
- 目标是最小化换层次数 + 满足阻抗。

DSN 里直接写成 `(layer SIGNAL_1 (type signal) (direct horizontal))` `[实测]`——这就是层分配的结果表示。

### H4 全局布线：容量 + 协商拥塞

粗网格图，边容量 = 通道可容纳线数，需求 = 网数。用 PathFinder 式迭代：

```text
present_cost(e) = base(e) + alpha * usage(e)/capacity(e) + beta * history(e)
history(e) += gamma * max(0, usage(e) - capacity(e))
```

每轮 rip-up 超容量边上的网，重布。指标：超容量边数、总绕行比、未布通数。

### H5 详布：三角剖分 + A*

比栅格迷宫更适合任意角度障碍：对自由空间做约束 Delaunay，节点是三角形/边，A* 在边上扩展，天然支持 45°/任意角。`CTriangleRouter` + `CTriangleEdge` + `visit_octagon_position` 指向的就是这个路线 `[推断]`。

实现上可先用可见图 + 45° 段，规模上来再换三角剖分。

### H6 bundle 铺开

- leader 用 A* 走一条；
- follower 按法向偏移，拐角用 miter；
- 拐角处若间距崩塌，先“散开—再收拢”，或拆 bundle；
- 代价里加 `attachment_error`（偏离 leader 的程度）。

### H7 过孔最小化与合法化

- 代价里显式加 `w_via`；
- 先选孔再放孔，放不下就换 padstack 或移孔；
- 用 penalty area 做局部合法化；
- 注意 `MIN_BVIA_STAGGER` / `MAX_BVIA_STAGGER` 这类约束。

### H8 等长：先留空间，再调

等长失败大多不是算法问题，是**规划时没预留空间**。所以 `plan.tune_space` 必须在 P3 执行，给每根需要调的网分配一个“蛇形区”。调的时候用 delay = length×delay_factor + pin_delay，别只比几何长度。

### H9 清理与后处理

gloss（合并共线、45°、倒角）、center（焊盘间居中）、spread（拉开并行）、via-min。这些改动小但收益稳定，放在 DRC 之前、等长之后。

### H10 违规驱动的修复循环

把违规做成类型化对象，每类对应最小修复：

| 违规 | 首选修复 | 次选 |
|---|---|---|
| clearance | `shove` / 局部 reroute | 换层 |
| width | 换层/neck | 改规则（需人批） |
| hole-to-hole | 移孔 | 换 padstack |
| acute angle | `gloss` / miter | 重布该段 |
| length/skew | `tune` | 回 P3 补空间 |
| silk over pad | 移丝印 | — |

按区域批量修，避免“改一处、坏一处”的抖动。

---

## 7. 落到你现有的 Allegro 桥

你已经有 GUI 常驻 + TCP 9030 的 SKILL 桥，这比批处理路线现实得多（`allegro -nograph -b` 被 license 挡住）。

### 7.1 能力映射

| 你的算子 | SKILL 入口 | 备注 |
|---|---|---|
| 提交走线 | `axlDBCreateLine` / `axlDBCreatePath` | 你已验证 `axlDBCreateLine` 的三参用法 |
| 提交过孔 | `axlDBCreateVia` | 签名需实测，别猜 |
| 事务 | `axlDBTransactionStart/Commit/Rollback` | 正好做阶段事务 |
| DRC | `axlDRCUpdate` + `axlDRCGetCount` + `axlDRCItem` | 你们已记录“DRC 列表会过期”，必须先 update |
| 约束读写 | `axlCNS*`（73 个） | 约束库的官方入口 |
| 平滑/推挤 | `axlSmoothItems` / `axlShoveItems` / `axlSmoothDesign` | 语义需实测，可能偏 shape |
| 宏算子 | `axlShell("auto_route")` 等 | `axlShell` 对不存在命令也返回 `t`，不能只看返回值 |

### 7.2 三个 MVP

**MVP-1（1 周）：可验证的单网闭环**

- 从 `.brd` 导出网表 + 焊盘 + 板框到 Python；
- Shapely 建障碍索引，可见图 A* 布一根网；
- 通过桥提交 `axlDBCreateLine`；
- `axlDRCUpdate` 后取违规数。
- 指标：单网成功率、DRC 数、往返时延。

**MVP-2（2–3 周）：阶段化多网**

- fanout 可行性检查（先不做真扇出，只做门禁）；
- 排序 + 层分配 + 逐网 A*；
- 失败进入邻域 rip-up；
- 每阶段事务 + best-so-far 快照（复制 `.brd`）。
- 指标：连通率、过孔数、总长、迭代次数。

**MVP-3（4–6 周）：bundle + 协商**

- bundle 分组与 leader-follower 铺开；
- PathFinder 式协商迭代；
- gloss/center/spread 后处理；
- 接一个 LLM 控制器，只调 10 个动词。

### 7.3 评测口径

建议固定六个数：连通率、DRC 分类计数、过孔数、总长、最大绕行比、墙钟时间；再加两个“agent 特有”的：每板 LLM 调用次数、人工干预次数。

基线用你自己的 L 型布线器（`cdx_route.il`）、FreeRouting、tscircuit autorouter 三者对齐。

---

## 8. 风险与开放问题

1. **`apr.exe` 需要单独的 Router 授权**，你的环境未必能跑。架构可以从符号和文档恢复，但“实测 pass 行为”可能做不了；用 `smart_route` 的公开教程数据做替代验证。
2. **`axlShell` 的返回值不可靠**，宏算子调用必须用“执行前后状态 diff”验证，而不是看返回值。
3. **DRC 缓存会过期**，所有验证前强制 `axlDRCUpdate`。
4. **SKILL 单线程**，桥一次只能一条命令；阶段内要批量化，别做成逐线段 RPC。
5. **Qt 产品选择对话框**仍是非交互启动的拦路虎。可试 `allegro -product help` 拿内部产品名 `[未验证]`，或用 UI Automation（`pywinauto` 的 `uia` 后端）按控件名点击，绕开 `SendKeys`。
6. **别把 LLM 放进内循环**。一次布线可能几十个 pass、上千次几何判定；LLM 只在阶段边界出现。

---

## 9. 实证：一次 autoroute 到底看到了什么

上文第 2 节是从菜单与符号还原的“应然顺序”。2026-11-21 在本机用 `lesson1.dsn` 跑了一次真实 autoroute，得到了“实然顺序”。

**能看到三层，成本递增：**

| 层 | 手段 | 本次产出 | 分辨率 |
|---|---|---|---|
| 阶段/pass 级 | 路由器自己写的 `.sts` 状态文件 | 14 行 pass 历史：`Fanout → Route ×6 → Clean ×2 → Route → Clean ×4` | 每个 pass |
| 文件级 | `FileSystemWatcher` + `bestsave` 落盘 | `best.wir` 被写 13 次，对应每轮“有改进”的 pass | 毫秒 |
| 函数级 | 调试器 / Frida 在 `CCommand`、`CTriangleRouter` 上下断点 | 本次未做，需要 Ghidra 先解 RTTI → vtable | 调用级 |

**最值钱的一条观察**：`best.wir` 写了 13 次，而 pass 表有 14 行。少的那一次最可能对应唯一一行全 0 变化的 `Route 10`。这用行为证明了 `bestsave` 是“只在结果变好时落盘”，也就是我们该实现的 best-so-far 检查点语义。

**冲突收敛曲线**（就是协商式重布该有的样子）：

```text
pass:   2     3     4     5     6    7
cross: 474 → 229 → 162 →  36 →   1 → 0
```

**边界**：pass 报告里没有类名。要把 `CCommand → CGuide → CRouteAssigner → CTriangleRouter → CPusher` 的真实调用对齐，必须在二进制里找 RTTI/vtable 下断点；本次只做到文件级。完整记录与复现命令见 [`demo/specctra-trace/RESULTS.md`](demo/specctra-trace/RESULTS.md)。

> 口径说明：本节的**架构结论**主要来自随产品发布的公开材料（`specctra.tgf` 菜单索引、tutorial `.do`、DSN 格式、`batchhelp`），这些可以正常引用；pass 数字只作一次性行为校准，不写进论文的“实验结果”，也不作为任何运行时依赖。

---

## 附录 A：证据文件

| 结论 | 证据 |
|---|---|
| 14 步 Autoroute 菜单 | `doc/specctra/specctra.tgf` |
| 真实阶段脚本 | `share/specctra/tutorial/alternat.do`、`basic.do` |
| 2102 条编辑器命令 | `doc/algcmdref/algcmdref.tgf` |
| 约束属性词表 | `doc/consmgr/consmgr.tgf` |
| 引擎类/方法/枚举 | `tools/bin/apr.exe` 的 MSVC 修饰名 |
| 组件=命令壳 | `tools/bin/{gloss,zrouter,ncroute}.exe` 均加载 `allegro_batch_sh64.dll` |
| DSN 结构（规则矩阵/层方向） | `share/specctra/tutorial/lesson1.dsn` |
| SKILL 算子入口 | `PCB Design Software/allegro-x/.../allegro_skill_index.md` |
| 现有桥与布线 demo | `cadence/pcb-editor/02_SKILL/bridge/`、`cadence/demo/routing/` |

## 附录 B：约束词表（节选，全部来自 `consmgr.tgf`）

- 间距矩阵：`LINE_TO_LINE_SPACING`、`LINE_TO_THRUVIA_SPACING`、`SMDPIN_TO_SMDPIN_SPACING`、`SHAPE_TO_SHAPE_SPACING`、`HOLE_TO_HOLE_SPACING`、`BONDWIRE_BONDWIRE_SPACING`……
- 物理：`MIN_LINE_WIDTH`、`MAX_LINE_WIDTH`、`MAX_VIA_COUNT`、`DIFFP_PRIMARY_GAP`、`MIN_BVIA_STAGGER`、`MAX_BVIA_STAGGER`
- 电气：`MAX_PARALLEL`、`MAX_XTALK`、`MAX_PEAK_XTALK`、`STUB_LENGTH`、`TOTAL_ETCH_LENGTH_MIN`、`MAX_EXPOSED_LENGTH`、`MAX_LINE_EXIT_ANGLE`、`PIN_DELAY`

这张表本身就是你 DSL 约束层的词表来源：**先用厂商已经验证过的约束名，再扩展自己的。**
