# Router CLI 与内核

Router 和 GUI、MCP 共用 `CadenceAuto.Core` 的执行模型。CLI 只负责把参数解释为持久化配置；产品选择、输入副本、子进程、超时、结果解析和错误事件都由 Core 完成。

## 职责划分

```text
workflow step (kind=plugin, plugin=cadence.router)
  -> bindings INPUT/OUTPUT to workflow locations
  -> routers/<routerId>/router.json
  -> RouterDefinition / RouterStage
  -> RouterPlan
  -> RouterCompiler
  -> router.do
  -> RouterRunner
       -> specctra.exe
       -> CadenceAgent.exe (UIA 产品选择)
       -> 等待进程结束 / 超时 / 清理进程树
  -> .did / .sts / .rte / .wir
  -> RouterReportParser
  -> run.json / router-result.json / events.jsonl
```

Router 是可插拔的 Plugin 配置。Plugin manifest 声明输入输出端口，Workflow 声明位置变量并
把变量绑定到端口。执行到该步骤时才加载 `router.json`。修改 Router 后，所有引用它的
workflow 下一次执行都会使用新参数。

位置表达式和校验规则见 [位置变量与插件端口](LOCATIONS.md)。

## 产品选择

默认 `ProductChoice=Allegro PCB Router`，含义是“在 Router 产品族中选择最高可用档位”，不是字符串完全匹配。

本机 25.1 实测顺序为：

1. `Allegro PCB Router 256U L with ADV and DFM Option and HP Option`
2. `Allegro PCB Router 6U with ADV and DFM Option and HP Option`
3. `Allegro Router Performance Option L with ADV rules`
4. 其他 Router 和 OrCAD Router 选项

选择流程使用实时 UIA 控件：

1. 找到标题为 `Product Selection` 的 MFC 对话框。
2. 按当前窗口树读取产品 `ListItem`，不保存绝对屏幕坐标。
3. MFC 列表按实时枚举到的目标序号执行 `Home` + 若干 `Down`，并检查 `CurrentIsSelected`。
4. 其他控件优先调用 UIA `SelectionItemPattern.Select()`；失败时才用本次读取到的动态控件矩形点击。
5. 点击 `Select Highlighted Product`。
6. 从 Cadence 自己生成的 `.did` 中读取 `select_product`，作为最终证据。

```powershell
cadence-auto router create my-route --product "Allegro PCB Router" --unit mil
cadence-auto router list
cadence-auto router view my-route
cadence-auto router rename my-route hd-route --name "高密度自动布线"
cadence-auto router product view my-route
cadence-auto router product set my-route "Allegro PCB Router"
cadence-auto router product set my-route "Allegro PCB Router 6U"
```

`product set` 的值是产品名正则。要固定使用某档位时可直接写该名称；要自动选最高档位时写产品族前缀。MFC 键盘路径不保存行号或坐标，序号每次从当前 UIA 列表重新计算。

## 作为 Workflow 步骤

先创建 Router，再把它插入 workflow：

```powershell
cadence-auto workflow create board-flow --name "板级流程"
cadence-auto workflow location set board-flow OUTPUT '${RUN_DIR}/router'
cadence-auto router attach board-flow my-route --step routing --name "自动布线"
cadence-auto workflow view board-flow
cadence-auto exec board-flow
```

也可以直接新增 router 步骤：

```powershell
cadence-auto workflow step add board-flow routing --kind plugin `
  --plugin cadence.router --config my-route `
  --bind INPUT=INPUT --bind OUTPUT=OUTPUT
```

生成的步骤只包含引用：

```json
{
  "id": "routing",
  "name": "自动布线",
  "kind": "plugin",
  "plugin": "cadence.router",
  "config": "my-route",
  "bindings": {
    "INPUT": "INPUT",
    "OUTPUT": "OUTPUT"
  }
}
```

`INPUT` 是文件选择器注入的只读当前文件，`OUTPUT` 是 workflow 自己的位置变量。Router Plugin
只收到绑定到 `INPUT` 和 `OUTPUT` 的两个绝对路径，不接收整个 workflow 路径表。

Router 的隐藏 UID 在创建时自动生成。Workflow 步骤保存 `configUid`，因此修改 Router 的可读
ID 或显示名称不会断引用。

执行前会检查 `.dsn` 后缀、文件/目录类型和端口绑定。Warning 默认阻止运行，只有对应编号被忽略
后才继续。若删除仍被引用的 Router，CLI 会拒绝；需要强制删除时使用 `--force`。

旧版内嵌 Router 的 workflow 可用下面的命令迁移：

```powershell
cadence-auto router migrate old-router-workflow --router reusable-route --step routing
```

迁移会创建独立 `router.json`，把 workflow 改成 router 步骤引用，并移除内嵌 `routerPlan`。

## 阶段命令

查看当前内置能力和语法成熟度：

```powershell
cadence-auto router capabilities
cadence-auto router capabilities --json
```

新增阶段：

```powershell
cadence-auto router stage add my-route setup --kind setup --clearance 7 --width 7 --grid smart
cadence-auto router stage add my-route bus --kind bus --mode diagonal
cadence-auto router stage add my-route fanout --kind fanout --passes 5
cadence-auto router stage add my-route route --kind route --passes 25
cadence-auto router stage add my-route clean --kind clean --passes 2
cadence-auto router stage add my-route output --kind output --routes final.rte --status final.sts
```

修改、禁用、删除和查看：

```powershell
cadence-auto router stage modify my-route route --passes 50 --effort 16
cadence-auto router stage modify my-route clean --disable
cadence-auto router stage view my-route route
cadence-auto router stage list my-route
cadence-auto router stage del my-route clean
```

生成并检查 `.do`，但不启动 Cadence：

```powershell
cadence-auto router plan my-route
```

## 非自动布线能力

SPECCTRA 的职责不只有“一键 autoroute”。CLI 把可复用阶段拆开，既可以组合成完整流水线，也可以只执行一个工序。

| 工序 | CLI `kind` | 作用 | 主要参数 | 当前状态 |
|---|---|---|---|---|
| 规则/网格 | `setup` | 线宽、间距、网格和单位 | `clearance`、`width`、`grid`、`unit` | typed，本机实测 |
| 总线 | `bus` | 总线预布/对角总线 | `mode=diagonal` | typed，本机随装教程实测 |
| 扇出 | `fanout` | BGA/SMD 逃逸、预放过孔 | `passes` | typed，本机实测 |
| 自动布线 | `route` | `route` 或 `smart_route` | `passes`、`effort`、`mode` | typed，本机实测 |
| 清理 | `clean` | 合并、减孔、改善几何 | `passes` | typed，本机实测 |
| 载入 | `read` | 读入已有 route/session | `what`、`file` | typed，语法待更多样本覆盖 |
| 写回 | `write` | 输出当前布线 | `what`、`file` | typed，本机实测 |
| 报告 | `report` | 输出状态和 pass 表 | `what`、`file` | typed，本机实测 |
| 最终输出 | `output` | 一次生成 `.rte` 和 `.sts` | `routes`、`status` | typed，本机实测 |
| 过孔规划 | `seed-vias` | 预置孔/规划 | `--raw` | unverified-syntax |
| 键合线 | `wirebond` | APD/SiP 引线键合 | `--raw` | unverified-syntax |
| 质量批评 | `critic` | 规则和质量检查 | `--raw` | unverified-syntax |
| 屏蔽/伴随地 | `shield` | 屏蔽走线处理 | `--raw` | unverified-syntax |
| 过滤 | `filter` | 限定网络/区域 | `--raw` | unverified-syntax |
| 居中 | `center` | 通道内居中 | `--raw` | unverified-syntax |
| 展开 | `spread` | 并行线拉距 | `--raw` | unverified-syntax |
| 测试点 | `testpoints` | 测试点分配 | `--raw` | unverified-syntax |
| 斜接 | `miter` | 倒角/45 度化 | `--raw` | unverified-syntax |

复杂或尚未取得本机逐项命令正文的工序不会猜语法。用 `--raw` 明确记录经过手工验证的 `.do` 行，编译器会写入 `unverified-syntax` 警告。

```powershell
cadence-auto router stage add my-route center --kind center --raw "center <verified do syntax>"
```

## 只做某一段

只做扇出：

```powershell
cadence-auto router create fanout-only
cadence-auto router stage add fanout-only setup --kind setup --clearance 7 --width 7 --grid smart
cadence-auto router stage add fanout-only fanout --kind fanout --passes 5
cadence-auto router stage add fanout-only output --kind output
```

清理已有布线：

```powershell
cadence-auto router create clean-only
cadence-auto router stage add clean-only read --kind read --what routes --file input.rte
cadence-auto router stage add clean-only clean --kind clean --passes 4
cadence-auto router stage add clean-only output --kind output --routes cleaned.rte --status cleaned.sts
```

智能布线：

```powershell
cadence-auto router stage add my-route smart --kind route --mode smart
```

## 执行、输出与反馈

```powershell
cadence-auto router run my-route --dsn D:\boards\a.dsn --out D:\router-results
cadence-auto router report D:\router-results\<run-id> --json
cadence-auto router compare D:\router-results\<run-a> D:\router-results\<run-b>
```

`--dsn` 未提供时，`router run` 使用 `file add` 队列中的全部 `.dsn`，按添加顺序连续执行。`--out` 会覆盖工作区默认结果根目录。

每次文件运行至少保存：

| 文件 | 内容 |
|---|---|
| `router.do` | 本次实际执行的批处理语言 |
| `<run>.did` | Cadence 自己记录的命令行、`select_product` 和命令回显 |
| `<name>.sts` | 连接率、未连接数、过孔数、长度和逐 pass 历史 |
| `<name>.rte` | 布线几何 |
| `best.wir` | 最优中间状态 |
| `router-result.json` | 结构化产品、指标、pass、警告和产物索引 |
| `run.json` | 多文件运行、步骤状态和错误事件 |
| `events.jsonl` | 可供 GUI/MCP 流式消费的事件 |

错误、超时、产品或状态缺失都会进入现有 `ErrorEvent` 和 `RunService` 状态机。调用方不需要解析终端文字来判断结果。

## 已验证基线

`evidence/router-lesson1/` 保存了本机 SPB 25.1 的实测证据：

- 产品：`Allegro PCB Router 256U L with ADV and DFM Option and HP Option`
- 输入：随装 `lesson1.dsn` 的副本
- 阶段：setup → bus diagonal → fanout → route → clean → output
- 完成率：100%
- 未连接：0
- 过孔：123
- 产品选择验证：`.did` 中 `select_product` 为 256U
