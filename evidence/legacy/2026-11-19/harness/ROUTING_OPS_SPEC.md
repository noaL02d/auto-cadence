# PCB 布线算子规格 v0.2

| 项 | 值 |
| --- | --- |
| 版本 | v0.2（草案） |
| 日期 | 2026-11-22 |
| 取代 | [routing_ops.yaml](routing_ops.yaml) v0.1（保留原件，不覆盖） |
| 范围 | 布线：fanout → 全局 → 详布 → 协商 → 清理 → 等长 → 铜皮 → 签核 |
| 不覆盖 | 布局、原理图、封装设计、制造执行、具体后端实现 |
| 依据 | v0.1 算子表；[ALLEGROX_ROUTING_DECOMPOSITION.md](../ALLEGROX_ROUTING_DECOMPOSITION.md)；[specctra-trace/RESULTS.md](../demo/specctra-trace/RESULTS.md)；[metrics.md](<../../Zijian Liang/repro/results/metrics.md>) |

读者：准备实现调度器或某个算子的工程师。目标是**看完就能动手，不需要再问"这个算子该返回什么、失败算什么"**。

---

## 1. 定位与边界

这套规格解决一个问题：**agent 只做语义决策，几何全部下沉给确定性求解器，而两者之间用一组有类型、有前置/后置条件、可组合、可回滚的算子连接。**

三个直接推论：

1. 算子不是"函数库"，是**带契约的命令**。每个算子都要说清输入、输出、前置条件、失败模式和谁来验证。
2. 算子必须能组合成阶段机。单独一个 `route_net` 没有意义，`fanout → plan.corridor → route_bundle → verify.drc` 才有。
3. 算子必须能失败得清楚。失败不是抛异常，是返回一个**可被上层路由的 `Violation`**。

不在本规格内：布局算子（放置、对齐、分区）、原理图生成、封装库管理、具体布线内核实现。

三种读法：

- **评审**：第 2 章原则 → 第 5 章目录 → 10.3 检查清单。
- **实现**：第 3 章数据模型 → 第 5 章算子表 → 第 6 章组合与阶段机 → 第 9 章适配层。
- **选算法**：第 8 章 → 10.1 三个案例走查。

---

## 2. 设计原则

| # | 原则 | 落到规格里的约束 |
| --- | --- | --- |
| P1 | LLM 输出 guide，不输出坐标 | LLM 动词表里没有任何接收坐标的参数；`guide` 是拓扑 + 层序 + 走廊 |
| P2 | 执行器说成功不算数，验证器说了算 | 每个 `exec.*` 必须声明 `verify_hook`，且验证层独立于执行层 |
| P3 | 每个阶段一个事务 | `tx(op)` = checkpoint → execute → verify → commit / rollback |
| P4 | 代价权重阶段内冻结 | `run.negotiate` 的 `w_*` 只能在阶段边界修改 |
| P5 | fanout 前置，等长空间先预留 | 阶段机里 P2 在 P3 前，`plan.tune_space` 在 `exec.route_*` 前 |
| P6 | bundle 是一等公民 | `Bundle` 是独立对象，不是"一组碰巧同向的网" |

补充两条工程约束：

- **确定性优先**：能在 10 ms 内用代码判定的事，不问 LLM。
- **失败可归因**：每个 `Violation` 必须带 `class`、`severity`、`suggested_verb`，否则视为规格缺陷。

---

## 3. 数据模型

### 3.1 DesignState（LLM 可见状态）

只给"可决策的压缩状态"，不给几何明细。目标 1–2k token，超出按 `top_k` 截断。

```json
{
  "board": {"layers": 6, "thickness_mm": 1.6, "min_width_mm": 0.1, "min_clearance_mm": 0.1},
  "nets": {"total": 412, "routed": 0, "critical": 37, "diff_pairs": 14},
  "fanout": {"components_needing": 6, "failed_pins": 3, "est_vias": 188},
  "congestion": {"L1": 0.82, "L2": 0.31, "L3": 0.27, "L4": 0.44},
  "hotspots": [{"bbox": [12.0, 8.0, 28.0, 19.0], "layer": "L1", "over_capacity": 11}],
  "blocked": [
    {"net": "DDR_DQ7", "reason": "escape", "pin": "U3.A12"},
    {"net": "PCIE_TX0_P", "reason": "length_window", "deficit_mm": 6.4}
  ],
  "budget": {"passes_used": 12, "passes_max": 40, "seconds_used": 93, "llm_calls_used": 4},
  "candidates": [
    {"action": "replan_layers", "est_gain": 0.18, "cost": "medium"},
    {"action": "split_bundle(DDR_DQ)", "est_gain": 0.07, "cost": "low"}
  ]
}
```

字段规则：

| 字段 | 语义 | 截断策略 |
| --- | --- | --- |
| `board` | 叠层与最小规则 | 不截断 |
| `nets` | 总量与关键网计数 | 不截断 |
| `fanout` | 需要扇出的器件数、失败引脚、预估孔数 | 失败引脚只列前 20 |
| `congestion` | 每层归一化拥塞 0–1 | 按层全列；层数 > 8 时只列信号层 |
| `hotspots` | 超容量区域 | top 5，按 `over_capacity` 降序 |
| `blocked` | 当前卡住的网及原因 | top 10，按严重度排序 |
| `budget` | 已用/上限 | 不截断 |
| `candidates` | 求解器预计算的动作 + 预估收益 + 代价 | top 5 |

`candidates` 是这套规格的关键：**候选由确定性代码算，LLM 只做选择**。没有候选时，LLM 只能调 `get_state` 或 `escalate`。

### 3.2 Guide 与 Bundle

```text
Guide  = {id, net|bundle, layer_seq[], waypoints[], corridor_width_mm, source_phase}
Bundle = {id, nets[], pitch_mm, width_mm, attachment_weight, split_policy}
```

- `layer_seq` 是允许经过的层顺序，不是逐段层号；详布器可在相邻层内调整。
- `waypoints` 是走廊控制点，粗粒度，单位 mm；不是走线折点。
- `corridor_width_mm` 是该 bundle/net 在走廊里占的总宽度，包含间距。
- `Bundle.split_policy` 取 `none | by_width | by_direction | manual`。

### 3.3 结果对象

```text
OpResult  = {op_id, status, artifacts[], metrics{}, violations[], state_delta, next_candidates[]}
status    = ok | rejected | failed | skipped
Violation = {class, severity, bbox, net, layer, evidence, suggested_verb}
Checkpoint= {id, kind: full|diff, metrics{}, handle}
Budget    = {passes, seconds, llm_calls, via_total, ripup_radius}
```

规则：

- `rejected` = 前置条件不满足，未执行；`failed` = 执行了但没达到后置条件。两者必须分开，否则上层无法决定"重试"还是"改方案"。
- `state_delta` 只记录增量（变更对象 id + 字段），用于回滚与 diff。
- `Violation.suggested_verb` 必须是第 7 章的 10 个动词之一。

### 3.4 OpSpec 字段

每个算子必须声明以下字段，缺一视为不完整：

| 字段 | 取值 | 说明 |
| --- | --- | --- |
| `id` | `layer.name` | 全局唯一，稳定不改 |
| `layer` | perceive/plan/execute/verify/control | 五层 |
| `purpose` | 一句话 | 不超过 40 字 |
| `inputs` | 类型列表 | 引用 3.1–3.3 的对象 |
| `outputs` | 类型列表 | 必须是可验证对象 |
| `preconditions` | 断言列表 | 不满足返回 `rejected` |
| `postconditions` | 断言列表 | 不满足返回 `failed` |
| `failure_modes` | 枚举列表 | 每个都要有去向 |
| `mutates` | none/read/local/global | 决定能否并行、能否事务 |
| `determinism` | det/heur/llm | 标 `llm` 的必须可关闭 |
| `cost_class` | ms/s/min | 决定放在内循环还是终评 |
| `verify_hook` | 算子 id | 验证层入口 |
| `reversible` | bool | 是否支持 rollback |

---

## 4. 算子分类维度

| 维度 | 取值 | 使用规则 |
| --- | --- | --- |
| 变更性 | pure / read / mutate | `plan` 必须 pure；`perceive`/`verify` 只读；`exec` 可 mutate |
| 确定性 | det / heur / llm | `llm` 只能出现在感知的语义分组和顶层选择，不出现在几何路径上 |
| 作用域 | local / region / global | `local` 可在 `par` 里并行；`global` 必须串行 |
| 可逆性 | atomic / reversible / irreversible | `irreversible` 算子禁止在无 checkpoint 时执行 |
| 代价 | ms / s / min | `min` 级只能出现在 P7 之后或终评 |

据此得到三条硬规则：

1. `exec.*` 全部要求 `reversible=true`，否则必须先 `run.checkpoint`。
2. `verify.*` 永远只读，不允许"顺手修一下"。
3. `plan.*` 不得读写设计几何，只消费 `DesignState` 与规则。

---

## 5. 算子目录

38 个核心算子，全部继承 v0.1 的 id；另列 2 个可选算子。计数：感知 4、规划 7、执行 17、验证 6、控制 4。

### 5.1 感知层（4）

| id | 目的 | 输入 → 输出 | 关键前置 | 失败模式 | 验证钩子 |
| --- | --- | --- | --- | --- | --- |
| `perceive.snapshot` | 生成压缩状态 | design, detail_level → DesignState | 设计已加载 | `stale_state` | 无（只读） |
| `perceive.congestion` | 算拥塞与热点 | design, grid_step → per_layer_capacity, demand, hotspots | 有层与规则 | `grid_too_coarse` | `verify.drc`（抽样） |
| `perceive.escape_feasibility` | 判断引脚能否逃逸 | components, pitch_threshold → feasible_pins, blocked_pins, est_vias | 有封装与 padstack | `channel_insufficient`, `padstack_missing` | `verify.drc` |
| `perceive.length_gap` | 算等长缺口 | nets, length_rules → deficit_mm_per_net, tune_regions_needed | 有长度规则 | `no_length_rule` | `verify.length_skew` |

`detail_level` 取 `summary | standard | full`；默认 `standard`，即 3.1 的字段集。`summary` 只保留 board/nets/budget/candidates。

### 5.2 规划层（7）

| id | 目的 | 输入 → 输出 | 关键前置 | 失败模式 | 验证钩子 |
| --- | --- | --- | --- | --- | --- |
| `plan.order` | 决定布线顺序 | nets, criticality, weights → net_sequence | 权重已冻结 | `empty_net_set` | 无（纯函数） |
| `plan.layers` | 层方向与层分配 | stackup, nets, direction_policy → layer_assignment | 层数 ≥ 2 | `layer_count_insufficient` | `verify.return_path` |
| `plan.escape_pattern` | 选逃逸模式 | pins, pattern_library, via_budget → pin_to_pattern, pin_to_channel | 可行性已通过 | `no_matching_pattern` | `verify.drc` |
| `plan.bundle` | 成组与组内顺序 | nets, net_sequence, semantic_groups → bundles, intra_bundle_order | 有语义分组或几何聚类 | `bundle_too_wide` | `verify.drc` |
| `plan.corridor` | 生成 guide | bundles, congestion, obstacles → guides | bundle 已定 | `no_corridor`, `guide_conflict` | `verify.connectivity` |
| `plan.tune_space` | 预留等长空间 | nets_with_length_rules, free_area → tune_regions | 详布尚未开始 | `space_insufficient` | `verify.length_skew` |
| `plan.via_budget` | 分配每网孔预算 | nets, max_via_count_rules → per_net_via_budget | 规则已编译 | `budget_infeasible` | `verify.dfm` |

`plan.order` 的默认打分（v0.1 沿用）：

```text
score = w1*criticality + w2*(1/slack) + w3*difficulty + w4*length_sensitivity
```

四个权重在阶段开始时冻结；`plan.order` 只改顺序，不改权重。

### 5.3 执行层（17）

| id | 目的 | 输入 → 输出 | 失败模式 | 验证钩子 |
| --- | --- | --- | --- | --- |
| `exec.fanout` | BGA/细间距逃逸 | component, pattern, via_budget → fanout_geometry, vias | `no_channel`, `via_conflict`, `drc` | `verify.drc` |
| `exec.route_net` | 单网两点布线 | net, guide, width, allowed_layers → segments, vias | `no_path`, `drc_conflict` | `verify.connectivity` |
| `exec.route_multipin` | 多引脚树 | net, pins, topology → tree_segments, vias | `steiner_point_unreachable` | `verify.connectivity` |
| `exec.route_bundle` | 成组铺开 | bundle, guide, pitch, attachment_weight → segments_per_net, vias | `corner_spacing_collapse`, `width_exceeded` | `verify.drc` |
| `exec.route_diffpair` | 差分对耦合布线 | pair, guide, gap, layer_pair → segments, vias, skew | `gap_violation`, `skew_exceeded` | `verify.length_skew` |
| `exec.via_insert` | 选孔/放孔 | net, layer_pair, padstack_set → vias | `no_legal_padstack` | `verify.dfm` |
| `exec.via_legalize` | 移孔合法化 | vias, penalty_areas → moved_vias | `no_free_slot` | `verify.drc` |
| `exec.shove` | 推挤已有线 | scope, max_push_distance → displaced_geometry | `push_avalanche` | `verify.drc` |
| `exec.ripup` | 拆除邻域 | scope, radius → removed_nets | `over_removal` | `verify.connectivity` |
| `exec.tune_accordion` | 蛇形等长 | net, target_len, region → tuned_geometry | `space_insufficient`, `drc` | `verify.length_skew` |
| `exec.tune_phase` | 差分相位 | pair, target_skew → tuned_geometry | `space_insufficient` | `verify.length_skew` |
| `exec.gloss` | 合并/45°/倒角 | scope, merge_collinear, miter_45 → smoothed_geometry | `drc_regression` | `verify.drc` |
| `exec.center` | 焊盘间居中 | scope → centered_geometry | `channel_too_narrow` | `verify.drc` |
| `exec.spread` | 拉开并行线 | scope, min_gap → spread_geometry | `space_insufficient` | `verify.drc` |
| `exec.pour` | 铺铜 | region, net, clearance → shape | `isolated_island`, `thermal_insufficient` | `verify.dfm` |
| `exec.void` | 铜皮挖空 | shape, keepouts, clearance → voids | `void_breaks_reference` | `verify.return_path` |
| `exec.testpoint` | 测试点 | net, side, grid → testpoints | `no_landing_site` | `verify.dfm` |

执行层的三个统一约束：

1. 全部返回 `segments`/几何增量，不返回整板几何。
2. 全部必须 `reversible`；`exec.shove`、`exec.ripup`、`exec.pour` 在无 checkpoint 时拒绝执行。
3. 每个 `exec.*` 执行后必须调一次 `verify_hook`，否则事务不成立。

### 5.4 验证层（6）

| id | 检查 | 输出 | 严重度 | 备注 |
| --- | --- | --- | --- | --- |
| `verify.connectivity` | 开路/短路 | open_nets, shorts | blocking | 几何接触 + 网络归属 |
| `verify.drc` | 规则违例 | violations_by_class | blocking | Allegro 侧需先 `axlDRCUpdate`，列表是缓存 |
| `verify.length_skew` | 线长/组内偏差 | per_net_length, per_group_skew | blocking_if_constrained | 只对声明了长度规则的网 |
| `verify.impedance` | 阻抗 | per_net_z0, deviation | warning/blocking | 需要叠层与线宽 |
| `verify.return_path` | 参考面连续 | plane_discontinuities | blocking_if_constrained | 跨分割、换参考层 |
| `verify.dfm` | 可制造性 | annular_ring, aspect_ratio, mask_sliver | warning | 环宽、纵横比、阻焊桥 |

验证层是**唯一权威**。任何 `exec.*` 返回 `ok` 但验证失败，以验证为准，并按 6.2 回滚。

### 5.5 控制层（4）

| id | 目的 | 输入 → 输出 | 关键语义 |
| --- | --- | --- | --- |
| `run.pipeline` | 跑阶段机 | phase_schedule, budgets → trace | 按 P0–P9 顺序，遇门禁失败按路由表跳转 |
| `run.negotiate` | 协商拥塞迭代 | max_iters, alpha, beta, gamma → negotiation_trace | 见下式 |
| `run.checkpoint` | 保存检查点 | scope, metrics → checkpoint_id | 保留 best-so-far，不只是"当前" |
| `run.rollback` | 回滚 | checkpoint_id → restored_state | 回滚后下游产物全部失效 |

`run.negotiate` 的代价更新（v0.1 沿用）：

```text
present = base + alpha * usage/cap + beta * history
history += gamma * overflow
```

停机：`overflow == 0` 或达到 `max_iters` 或 `max_passes`。达到上限仍有 overflow 时，返回带热点的 `Violation`，由 LLM 决定 `escalate` 还是换策略。

### 5.6 可选算子（2）

| id | 目的 | 何时启用 | 风险 |
| --- | --- | --- | --- |
| `perceive.net_semantics` | 从命名/原理图推断总线与差分对 | 有原理图层或规范命名时 | LLM 误判分组会放大到 bundle |
| `run.escalate` | 结构化升级给人 | 预算耗尽或需放宽约束 | 必须有 `evidence`，否则升级无意义 |

---

## 6. 组合与执行模型

### 6.1 五种组合子

| 组合子 | 语义 | 适用 | 禁止 |
| --- | --- | --- | --- |
| `seq(a, b, c)` | 顺序执行，前一个 `ok` 才继续 | 阶段内默认 | 前一个 `rejected` 时不得跳过 |
| `par(a, b)` | 并行执行 | 独立网/独立区域、只读感知 | 共享几何的 `exec.*`、`global` 作用域算子 |
| `guard(cond, op)` | 条件满足才执行 | 适配层能力探测、可选阶段 | 条件不得依赖 LLM 自然语言判断 |
| `retry(n, op)` | 最多 n 次，同参数 | 幂等算子 | 非幂等算子（`shove`/`ripup`/`pour`） |
| `tx(op)` | checkpoint → op → verify → commit/rollback | 所有 `exec.*` | 无 `verify_hook` 的算子 |

组合的类型规则（纸面可检查）：

```text
seq:  out(a).provides ⊇ in(b).requires
par:  mutates(a)=none ∨ scope(a)∩scope(b)=∅
tx:   op.verify_hook ≠ null ∧ op.reversible = true
retry: op.idempotent = true
```

### 6.2 事务边界

```text
run.checkpoint(best_so_far)
  → exec.op(...)
  → verify.hook(...)
  → if pass: run.checkpoint(candidate) + commit
  → if fail: run.rollback(last_good) + emit Violation{suggested_verb}
```

三条实现要求：

1. checkpoint 记录**指标向量**（连通率、DRC 数、线长、过孔、时间），不是只记录几何。
2. best-so-far 按指标向量比较，不按"最新"覆盖；这与 Allegro 的 `bestsave` 一致。
3. 回滚后，所有下游 guide/tune_region 标记为 `stale`，不得复用。

### 6.3 阶段机 P0–P9

| 阶段 | 进入条件 | 主要算子 | 门禁 | 不通过去向 |
| --- | --- | --- | --- | --- |
| P0 约束编译 | 网表/规则变更 | （规则编译，规格外） | 规则无自相矛盾 | 问人 / 标冲突 |
| P1 可行性 | 布局冻结 | `perceive.escape_feasibility`, `perceive.congestion` | 逃逸可行、预估拥塞 < 阈值 | 回布局 |
| P2 fanout | 有细间距/BGA | `plan.escape_pattern`, `exec.fanout`, `verify.drc` | 每个引脚有逃逸、孔数在预算内 | 换 pattern / 换层 / 问人 |
| P3 全局规划 | fanout 完成 | `plan.order/layers/bundle/corridor/tune_space/via_budget` | 每网有 guide、超容量边 < 阈值 | 重排 / 换层 / 拆 bundle |
| P4 详布 | guide 就绪 | `exec.route_net/multipin/bundle/diffpair` | 连通率与 DRC 在预算内 | 邻域 rip-up |
| P5 协商 | 仍有未布通 | `run.negotiate`, `exec.ripup`, `exec.shove` | 未布通 = 0 且 overflow = 0 | 预算耗尽 → 带热点升级 |
| P6 清理 | 100% 连通 | `exec.gloss/center/spread`, `verify.drc` | 清理后 DRC 仍干净 | 回滚该步 |
| P7 等长 | 有长度/相位约束 | `exec.tune_accordion/tune_phase`, `verify.length_skew` | 组内偏差在容差内 | 回 P3 补空间 |
| P8 铜皮 | 布线稳定 | `exec.pour/void`, `verify.return_path` | 无孤岛、参考面完整 | 调整 pour/void |
| P9 签核 | 以上全过 | `verify.*` 全集 | DRC/连接/长度/阻抗/DFM 全过 | 按违规类型分派回对应阶段 |

```mermaid
flowchart TD
    P0[P0 约束编译] -->|规则冲突| H[人]
    P0 --> P1[P1 可行性]
    P1 -->|不可行| L[回布局]
    P1 --> P2[P2 fanout]
    P2 -->|失败| H
    P2 --> P3[P3 全局规划]
    P3 -->|超容量| P3
    P3 --> P4[P4 详布]
    P4 --> P5[P5 协商]
    P5 -->|overflow=0| P6[P6 清理]
    P5 -->|预算耗尽| E[升级/换策略]
    P6 --> P7[P7 等长]
    P7 -->|空间不足| P3
    P7 --> P8[P8 铜皮]
    P8 --> P9[P9 签核]
    P9 -->|违例| P4
    P9 -->|通过| Done[完成]
```

### 6.4 预算与停机

沿用 v0.1 的 `safe_defaults`，并补三条"无改善"判据：

| 参数 | 默认 | 作用 |
| --- | --- | --- |
| `max_passes` | 40 | 总 pass 上限 |
| `max_llm_calls_per_board` | 12 | 防止 LLM 在死循环里烧 token |
| `ripup_radius_cells` | 3 | 邻域拆除半径 |
| `tune_min_clearance_factor` | 1.5 | 等长区最小间距系数 |
| `freeze_weights_within_phase` | true | 阶段内不改代价权重 |
| `no_improve_passes` | 3 | 连续 3 pass 冲突下降 < 10% 触发换策略 |
| `max_wall_clock_s` | 900 | 单板总时长上限 |
| `max_via_total` | 规则推导 | 全局孔预算 |

任一预算耗尽，返回 `Violation{class: budget_exhausted, severity: blocking, suggested_verb: escalate}`，并把 `hotspots` 与 `candidates` 一并返回。

---

## 7. LLM 接口

### 7.1 十个动词

| 动词 | 参数 | 返回 | 可触发的算子 |
| --- | --- | --- | --- |
| `get_state` | scope, detail_level | DesignState | `perceive.snapshot` |
| `plan` | strategy, weights, budget | PlanResult | `plan.*`（不含 `plan.corridor` 的几何执行） |
| `execute` | phase, scope, budget | PhaseResult | 该阶段允许的 `exec.*` |
| `repair` | scope, kind(ripup/shove/reroute), radius | RepairResult | `exec.ripup`, `exec.shove`, `exec.route_*` |
| `tune` | scope, target | TuneResult | `exec.tune_accordion`, `exec.tune_phase` |
| `verify` | checks[] | VerificationReport | `verify.*` |
| `rollback` | checkpoint_id | RestoredState | `run.rollback` |
| `commit` | — | CommitResult | `run.checkpoint` |
| `relax` | constraint, delta | RelaxResult | 需人批；不改几何 |
| `escalate` | reason, evidence | EscalationTicket | `run.escalate` |

### 7.2 决策权分层

| 决策 | LLM | 确定性求解器 | 验证器 |
| --- | --- | --- | --- |
| 哪些网属于同一接口/总线 | ✔ 语义判断 | 提供候选分组 | — |
| 布线顺序、策略、预算 | ✔ 选择 | 生成候选与代价估计 | — |
| 层方向、通道分配 | 可选策略 | ✔ | — |
| 具体坐标、拐点、过孔位置 | ✘ | ✔ | — |
| 冲突时 relax/reroute/拆 bundle/问人 | ✔ | 提供热点与代价 | — |
| 是否合规 | ✘ | — | ✔ 权威 |

### 7.3 反模式（出现即视为实现错误）

1. LLM 直接调 `exec.route_net` 并传坐标或 waypoints。
2. `plan.*` 里出现 LLM 写几何。
3. `verify.*` 返回"已自动修复"。
4. 没有 `candidates` 就让 LLM 自由发挥下一步。
5. 用 `retry` 包裹 `exec.shove` / `exec.ripup` / `exec.pour`。

---

## 8. 算法方向

### 8.1 端到端推荐路线

```text
逃逸可行性（pattern 库 + 最小费用匹配）
  → 网络排序（criticality × 1/slack × difficulty）
  → 层分配（方向策略 / 最小费用流）
  → 全局（协商拥塞 / 模式布线 + rip-up）
  → 详布（三角剖分 + A*，失败转邻域 rip-up）
  → 清理（gloss / center / spread）
  → 等长（预留空间 + 蛇形）
```

选择这条主路线的理由：它和 Allegro 的 14 步 Autoroute 菜单、开源 FreeRouting/OpenROAD 的两段式架构同构；每一段都有独立的验证钩子，失败可以局部回退，而不是整板重来。

### 8.2 分阶段算法候选

| 阶段/算子 | 主算法 | 备选 | 何时切换 |
| --- | --- | --- | --- |
| `perceive.congestion` | 均匀网格容量/需求模型 | 概率拥塞图；全局布线 rip-up 计数 | 网格步长 > 通道宽度一半时换概率图 |
| `perceive.escape_feasibility` | 逐引脚 pattern 可行性 + 最小费用二分匹配 | 小规模 ILP；贪心 + 局部修复 | 引脚 < 64 且失败率高时用 ILP |
| `plan.order` | 四因子加权排序 | rip-up-and-reroute 顺序；关键网优先 | 拥塞集中在少数网时改按热点排序 |
| `plan.layers` | 方向策略（H/V 交替） | 最小费用流；小规模 ILP | 层数 ≥ 8 或存在阻抗约束时用流模型 |
| `plan.escape_pattern` | pattern 库 + Hungarian | 逐引脚迷宫 | 库覆盖率 < 80% 时退回迷宫 |
| `plan.bundle` | 语义分组 + 方向/通道聚类 | 纯几何聚类 | 无语义信息时用几何 |
| `plan.corridor` | 粗网格模式布线（L/Z） | 整数最小费用流；Steiner 引导 | 走廊冲突 > 阈值时用流模型 |
| `plan.tune_space` | 自由空间距离变换 + 矩形预留 | 通道布线预留；与 corridor 联合求解 | 预留区被走廊占用时回 P3 联合重排 |
| `exec.fanout` | dogbone / via-in-pad 模板 | 逐引脚 A* | 模板放不下或 padstack 不允许时 |
| `exec.route_net` | 三角剖分 + A*（Allegro `CTriangleRouter` 为推断） | 可见图；Hightower 线搜索 | 大障碍稀疏场景用可见图 |
| `exec.route_multipin` | RMST/Steiner 估计 + 顺序 A* | FLUTE/GeoSteiner 预计算 | 引脚数 > 8 时用 Steiner |
| `exec.route_bundle` | 模板偏移曲线 / 通道布线 | 带间距约束的 bundle-aware A* | 拐角间距崩塌时改 A* |
| `exec.route_diffpair` | 中心线 + 双侧偏移 | 耦合状态 A*（(p,n) 联合） | 偏移法产生 gap 违例时 |
| `exec.via_insert` | padstack 过滤 + 最小费用指派 | 贪心最近合法孔 | 孔密度高时用指派 |
| `exec.via_legalize` | 局部搜索 / 最小费用匹配 | LSM 式合法化 | 邻域拥挤时用 LSM |
| `exec.shove` | push-and-shove（KiCad PNS 式） | 直接 rip-up 重布 | 推挤雪崩时改 rip-up |
| `exec.ripup` | 半径邻域 + 历史代价 | 关键网保护式拆除 | 反复拆同一网时加保护 |
| `exec.tune_accordion` | 预留区内的 accordion/trombone | 螺旋；锯齿 | 空间窄时用螺旋 |
| `exec.tune_phase` | 差分对耦合蛇形 | 单侧补偿 | 单侧补偿导致 gap 违例时 |
| `exec.gloss` | 共线合并 + 45° 倒角 + 去冗余孔 | 局部重布 | DRC 回归时回滚 |
| `exec.center` | 中轴（medial axis）居中 | 简单等距偏移 | 通道分叉时用中轴 |
| `exec.spread` | 斥力/约束求解 | 顺序推开 | 线数少时用顺序 |
| `exec.pour` | 多边形铺铜 + 热焊盘 | 网格洪泛 | 复杂挖空时用网格 |
| `exec.void` | 布尔差 + 间距 | 栅格化 | 形状复杂时 |
| `exec.testpoint` | 网格吸附 + 落点搜索 | 最近焊盘借用 | 无落点时升级 |
| `run.negotiate` | PathFinder 式 present/history 代价 | 模拟退火；遗传算法 | 收敛停滞时先调 α/β/γ，不轻易换元启发式 |

### 8.3 收敛证据与阈值

来自 `demo/specctra-trace/RESULTS.md`（Allegro PCB Router 25.1，lesson1，66 网 / 217 连接）：

- fanout 第 1 pass 放 173 个孔，剩 177 条待布。
- route 冲突：474 → 229 → 162 → 36 → 1 → 0，六轮收敛。
- clean 阶段在第 9、12 pass 各出现 1 次 `Fail`，之后继续；**清理不是单调的**。
- 总耗时约 3 秒。

据此定三条默认阈值：

| 判据 | 阈值 | 动作 |
| --- | --- | --- |
| 冲突下降率 | 连续 3 pass < 10% | 调大 `ripup_radius` 或换全局算法 |
| fanout 失败率 | > 5% 引脚 | 回 P1，不进入 P3 |
| clean 失败次数 | 同一区域 ≥ 2 次 | 接受 best-so-far，停止清理 |

### 8.4 不推荐的做法

- 不要用元启发式（SA/GA）做第一版详布：收敛不可解释，且无法给 LLM 提供"哪一段失败"。
- 不要把 `layers` 当成真实能力：tscircuit 后端不消费该字段，设了也没有效果。
- 不要用"布通率"单一指标验收：77% 布通但穿 keepout 的板子，在制造上是废板。
- 不要让 LLM 直接输出 A* 的代价权重序列；权重是阶段参数，不是逐步动作。

---

## 9. 后端适配层

适配层只做**能力探测 + 语义翻译**，不改算子语义。

### 9.1 tscircuit（本机基线）

| 事实 | 适配方式 |
| --- | --- |
| 待布走线 > 50 条时默认拒布 | 适配层在 P3 预检：超限则拆 phase 或开 `routeRemaining` |
| `routeRemaining={true}` 可绕过 50 条限制 | 作为显式策略，不默认开启（时间成本更高） |
| `layers={4}` 不改变任何结果 | 能力探测标记 `layer_switch: unsupported` |
| 放置 DRC 是硬门控 | P1 增加放置重叠检查，失败回布局 |
| keepout 声明成功但可能被穿过 | `verify.drc` 必须外挂几何检查，不信任后端"零报错" |

### 9.2 Allegro（商业后端）

| 事实 | 适配方式 |
| --- | --- |
| `axlShell` 对不存在命令也返回 `t` | 宏算子必须用"执行前后状态 diff"验证 |
| DRC 列表是缓存 | 验证前先 `axlDRCUpdate` |
| `bestsave` 保留历史最优 | 映射到 `run.checkpoint(best_so_far)` |
| 无界面批处理被 license 挡 | 只能走 GUI 常驻 + SKILL 桥；适配层暴露 `capability: gui_only` |

### 9.3 适配层接口（最小集）

```text
capabilities() -> {layer_switch, via_in_pad, teardrop, keepout_enforced, batch_mode}
preflight(rules) -> {ok | violations[]}
apply(op_artifacts) -> {ok | rejected | failed}
measure(checks[]) -> metrics{}
```

`capabilities()` 在 P1 调用一次并缓存；任何算子不得假设后端支持某个能力。

---

## 10. 验收

### 10.1 三个案例走查

| 案例 | 规模 | 应经过的关键算子 | 预期门禁风险 |
| --- | --- | --- | --- |
| tscircuit 30 通道 | 90 元件 / 90 走线，单层 | P1 → P3 → P4 → P6 | P3 触发 50 条容量适配；无 fanout |
| Allegro lesson1 | 66 网 / 217 连接，4 层 | P2 → P3 → P4 → P5 → P6 | P2 孔预算；P5 收敛 |
| 120 走线密板 | 120 元件 / 120 走线 | P3（phase 拆分）→ P4 → P5 | phase 增加 22% 描述与 45% 时间 |

走查要求：每个案例写出"经过哪些算子、在哪个门禁可能失败、失败后走哪条路"，不允许只写"应该能跑"。

### 10.2 失败模式闭环矩阵

| 失败模式 | 承接动词 | 承接验证 | 承接门禁 |
| --- | --- | --- | --- |
| `channel_insufficient` | `escalate` / `plan` | `verify.drc` | P2 → P1 |
| `padstack_missing` | `escalate` | `verify.dfm` | P2 |
| `layer_count_insufficient` | `relax` / `escalate` | `verify.return_path` | P3 |
| `bundle_too_wide` | `plan`（split） | `verify.drc` | P3 |
| `no_corridor` | `plan` | `verify.connectivity` | P3 |
| `no_path` | `repair(ripup)` | `verify.connectivity` | P4/P5 |
| `corner_spacing_collapse` | `plan`（split bundle） | `verify.drc` | P3 |
| `gap_violation` / `skew_exceeded` | `tune` / `repair` | `verify.length_skew` | P7 |
| `push_avalanche` | `rollback` | `verify.drc` | P4 |
| `drc_regression`（gloss） | `rollback` | `verify.drc` | P6 |
| `space_insufficient`（等长） | `plan` | `verify.length_skew` | P7 → P3 |
| `isolated_island` | `execute`（pour/void） | `verify.dfm` | P8 |
| `budget_exhausted` | `escalate` | — | 任意阶段 |

未单列的失败模式按类别兜底，不允许"无去向"：

| 类别 | 判据 | 兜底动词 | 兜底门禁 |
| --- | --- | --- | --- |
| 几何类 | 名字含 `drc` / `conflict` / `violation` / `collapse` / `narrow` | `repair`（先 rip-up，再 reroute） | 当前阶段重跑该门禁 |
| 空间类 | `space_insufficient` / `width_exceeded` / `no_free_slot` / `no_landing_site` | `plan`（重新分配空间或拆 bundle） | 回 P3 |
| 预算类 | `budget_*` / `over_removal` | `rollback` → `escalate` | 恢复 best-so-far |
| 能力类 | `padstack_*` / `no_matching_pattern` / `layer_count_*` / `channel_*` | `escalate` | 回 P1/P2 或问人 |
| 规则类 | `no_length_rule` / `guide_conflict` / `empty_net_set` | `relax` 或 `plan` | P0/P3 |
| 状态类 | `stale_state` / `grid_too_coarse` | `get_state`（重算） | 当前阶段 |

### 10.3 一致性检查清单

规格评审时逐条打勾：

- [ ] 38 个 id 与 v0.1 一一对应，无遗漏。
- [ ] 每个 `exec.*` 有 `verify_hook`（见 5.3 表第 5 列），并受 5.3 的统一 `reversible=true` 约束。
- [ ] 每个失败模式在 10.2 有承接行。
- [ ] 每个 P 阶段有进入条件、门禁、失败去向，无死路。
- [ ] `plan.*` 全部 `mutates=none`。
- [ ] `verify.*` 全部只读。
- [ ] 10 个动词没有坐标参数。
- [ ] `DesignState` 示例 ≤ 2k token。
- [ ] 所有算法候选都写了"何时切换"，没有只列名字的行。

### 10.4 v0.1 → v0.2 映射

| v0.1 算子 | v0.2 处理 | 说明 |
| --- | --- | --- |
| 38 个核心 id | 全部保留 | 不改名，避免已有引用失效 |
| `perceive.snapshot` | 保留 + 增加 `detail_level` | 支持 summary/standard/full |
| `plan.order` | 保留 + 明确权重冻结 | 权重只在阶段边界改 |
| `run.negotiate` | 保留 + 补停机判据 | 无改善 3 pass、预算上限 |
| `run.checkpoint` | 保留 + 指标向量 | best-so-far 而非 latest |
| `perceive.net_semantics` | 新增（可选） | 语义分组，默认关闭 |
| `run.escalate` | 新增（可选） | 结构化升级，需 evidence |

---

## 11. 开放问题

1. **guide 的粒度**：waypoints 放多少个点才既不限制详布、又能让重规划便宜？需要实验定标。
2. **bundle 的自动发现**：纯几何聚类能做到什么程度，语义分组何时必须引入 LLM？
3. **代价权重自适应**：阶段内冻结是硬规则，但阶段边界由谁触发——固定 pass 数还是指标拐点？
4. **多后端一致性**：同一份 guide 在 tscircuit 与 Allegro 上语义是否等价？需要一组对照实验。
5. **等长空间预留**：`plan.tune_space` 的可行域如何与 `plan.corridor` 联合求解，目前是串行近似。
