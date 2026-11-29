#!/usr/bin/env python3
"""Generate the Markdown body of the Cadence SPB 25.1 handbook."""

from __future__ import annotations

import csv
import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
CAT = ROOT / "catalog"
MAN = ROOT / "manual"


def read_csv(name: str) -> list[dict]:
    with (CAT / name).open(encoding="utf-8-sig", newline="") as fh:
        return list(csv.DictReader(fh))


FEATURES = read_csv("features.csv")
COMMANDS = read_csv("commands.csv")
SKILLS = read_csv("skill-functions.csv")
CLI = read_csv("cli-tools.csv")
APPS = read_csv("applications.csv")
FORMATS = read_csv("file-formats.csv")
LICENSES = read_csv("licenses.csv")


def md_table(rows: list[list[str]], headers: list[str]) -> str:
    out = ["| " + " | ".join(headers) + " |", "|" + "|".join(["---"] * len(headers)) + "|"]
    for row in rows:
        out.append("| " + " | ".join(str(x).replace("|", "\\|").replace("\n", " ") for x in row) + " |")
    return "\n".join(out)


def feature_table(product: str, module: str | None = None) -> str:
    rows = [f for f in FEATURES if f["product"] == product]
    if module:
        rows = [f for f in rows if module.lower() in f["module"].lower()]
    table = []
    for f in rows:
        table.append(
            [
                f["feature"],
                f["purpose"],
                f["inputs"],
                f["outputs"],
                f["notes"],
                f["test_status"],
            ]
        )
    return md_table(table, ["功能", "作用", "输入", "输出", "注意事项", "实测状态"])


def write(rel: str, text: str) -> None:
    path = MAN / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    text = text.replace("](../evidence/", "](../../evidence/")
    path.write_text(text.strip() + "\n", encoding="utf-8")
    print(rel)


def product_header(
    title: str,
    product: str,
    exe: str,
    positioning: str,
    data_model: str,
    startup: str,
    key_outputs: str,
    cautions: str,
    evidence: str,
) -> str:
    return f"""# {title}

> 适用范围：Cadence OrCAD X / Allegro X 25.1（SPB_25.1）。本文的“实测”只代表本机在记录日期可达的状态；许可服务停止时，已有成功记录与当前 blocked 状态分开标注。

## 产品定位

{positioning}

| 项 | 内容 |
|---|---|
| 产品组 | {product} |
| 主要入口 | `{exe}` |
| 安装根 | `D:\\software\\Cadence\\SPB_25.1` |
| 典型证据 | {evidence} |

## 启动与许可门禁

{startup}

启动器弹出的产品列表是**当前 license 文件允许签出的档位**，不是软件全部功能清单。自动化不要用“可执行文件存在”推断可运行；应先枚举产品框，再记录实际选择项和错误。

## 数据模型

{data_model}

## 功能模块

{feature_table(product)}

## 主要输入与输出

{key_outputs}

## 注意事项

{cautions}

## 自动化入口

- GUI：以原生窗口标题和控件树定位；Qt 与 MFC 对话框的控件树质量不同，AX 不可用时用截图+坐标兜底。
- CLI：优先使用工具自己的批处理帮助和退出码，不以 stdout 为空判断成功。
- SKILL：适用于 PCB Editor/APD 等共享 Allegro 引擎的会话；返回值类型要用 `%L` 输出。
- 未来 MCP：本手册只定义适配契约，见 [MCP 契约](../10_automation/mcp-contract.md)。

## 相关页面

- [总览与架构](../00_overview/README.md)
- [文件格式](../00_overview/file-formats.md)
- [自动化总览](../10_automation/README.md)
"""


def build_product_pages() -> None:
    write(
        "01_capture/README.md",
        product_header(
            "OrCAD Capture / Capture CIS",
            "Capture / Capture CIS",
            "Capture.exe",
            "Capture 是 SPB 原理图前端：把器件、连接、层次和属性组织成可检查、可导出、可与 PCB 交叉定位的设计数据库。Capture CIS 在同一编辑器上增加器件信息、供应链字段和 BOM 数据。",
            "工程以 `.opj` 组织，设计数据库为 `.dsn`；页内器件、网络、总线、端口、层次块是核心对象。网表、BOM 和交叉探测是它与 PCB/PSpice 的接口。",
            "本机启动会弹 `25.1 Capture CIS Product Choices`，实测列出 13 个套件项，包括 `OrCAD X Capture`、`OrCAD X Capture and CIS` 等。选择套件后才会进入工作区；本次复核时 Capture 主窗口一度无响应，作为当前环境 UI 风险记录，不把该次尝试算作打开成功。",
            "输入：`.opj/.dsn`、符号库、CIS 数据库、封装映射和 BOM 模板。输出：`.dsn`、Allegro/PSpice 网表、BOM、PDF/打印件、检查报告。",
            "`.dsn` 有两种完全不同的格式：Capture 原理图数据库与 SPECCTRA 布线交换文件同名。跨工具传递前必须核对来源和扩展名上下文。",
            "[产品选择截图](../evidence/screenshots/pcb-editor/07_pcb_product_choices.png)；Capture 对话框控件树见 [GUI 冒烟证据](../evidence/gui-smoke.md)。",
        ),
    )
    write(
        "02_pspice/README.md",
        product_header(
            "PSpice / PSpice Advanced Analysis",
            "PSpice / PSpice AA",
            "pspice.exe / pspiceaa.exe",
            "PSpice 是模拟与混合信号仿真线：从 Capture 原理图或网表建立模型、运行直流/交流/瞬态/噪声等分析，再用波形查看器检查结果。Advanced Analysis 增加灵敏度、优化、蒙特卡洛、最坏情况和 Smoke 应力检查。",
            "核心对象是网表、模型、分析配置、波形数据和测量函数。原理图工程负责模型与连接，`.cir`/`.out` 是可批处理、可回归的文本接口。",
            "PSpice 由产品选择框决定 AD/AA 与套件能力；Model Editor 也会出现 `25.1 PSpice Model Editor Product Choices`。当前复核没有签出许可，实际求解以历史样本和随装教程为依据，当前状态标为 blocked。",
            "输入：Capture 工程、`.cir` 网表、`.lib/.mod/.subckt` 模型、激励和分析设置。输出：`.out`、波形数据、测量值、蒙特卡洛/优化/应力报告。",
            "模型 pin mapping、AC 激励、瞬态步长和温度/容差设置是最常见的失真来源。PSpice AA 的高级分析可能改变设计变量，必须在副本上运行。",
            "历史 GUI 证据见 `evidence/legacy/2026-11-19/`；模型工具启动证据见 [GUI 冒烟证据](../evidence/gui-smoke.md)。",
        ),
    )
    write(
        "03_pcb-editor/README.md",
        product_header(
            "Allegro X PCB Editor",
            "Allegro X PCB Editor",
            "allegro.exe",
            "Allegro X PCB Editor 是板级实现中心：消费原理图/网表，维护器件、网络、叠层、约束、走线、铜皮、DRC 和制造输出。它也是本机自动化证据最完整的产品。",
            "设计数据库是 `.brd`。对象包括 Design、Component、Pin、Net、Cline、Via、Shape、Constraint、DRC、Text、Layer/Subclass。SKILL 的 `axl*` 函数可直接读写这些对象。",
            "启动会弹 `Cadence 25.1 ALLEGRO Product Choices`，实测 5 项：Allegro Enterprise PCB Designer、Allegro X Designer Plus、Allegro X Artist、Allegro X Designer、Allegro X Venture。当前复核选择 Enterprise 后能进入 Start Page，但打开设计的许可依赖 license 服务；`5280@localhost` 当前无监听时，Aurora/APD 会报 `No product licenses found`。",
            "输入：`.brd`、网表/ECO、封装库、焊盘栈、约束和叠层。输出：更新后的 `.brd`、DRC/报告、Gerber、Excellon、IPC-2581、IPC-356、PDF、IDX、STEP、DML、XML 等。",
            "传统 `allegro -nograph -b` 路线在本机曾因许可失败；已跑通的路线是 GUI 会话 + SKILL/桥接，以及不签出许可的转换 CLI。不要用同一个 `.brd` 并发写；所有写测试使用副本。",
            "[产品选择](../evidence/screenshots/pcb-editor/07_pcb_product_choices.png)、[板级界面](../evidence/screenshots/pcb-editor/06_pcb_editor_board.png)、[SKILL 桥接](../evidence/screenshots/pcb-editor/08_bridge_listening.png)。",
        ),
    )
    write(
        "04_router/README.md",
        product_header(
            "Allegro PCB Router / SPECCTRA",
            "Allegro PCB Router / SPECCTRA",
            "tools/bin/32bit/specctra.exe；apr.exe 为引擎",
            "Router 负责把已放置的 PCB 设计转换成扇出、走线和清理结果。它使用 SPECCTRA 的 DSN/DO/RTE/SES/WIR 交换体系，与 PCB Editor 的 `.brd` 数据库分工明确。",
            "Router 对象是设计、层、网络、连接、规则、guide、via 和 pass 统计。`.dsn` 是输入，`.do` 是批处理脚本，`.rte/.ses` 是回灌结果，`.sts/.wir` 是状态与检查点。",
            "Router 启动器有 24 个产品档位；本次复核时 `specctra.exe` 没有保持可见窗口，历史自动化通过产品选择脚本选择 `Allegro PCB Router 6U` 后完成了一次完整 fanout→route→clean。当前把“启动器档位可枚举”和“实际批处理成功”分开记录。",
            "输入：PCB Editor 导出的 SPECCTRA `.dsn`、层映射、规则和 `.do`。输出：`.rte/.ses`、pass 表、SS/STS 报告和回灌后的板级布线。",
            "DSN 扩展名与 Capture `.dsn` 冲突；不要把原理图数据库直接喂给 Router。自动布线完成后必须回灌并重新跑 DRC。",
            "[路由结果截图](../evidence/screenshots/router/board1_after.png)；pass 表和文件时间线见 `lab/demo/specctra-trace/RESULTS.md`。",
        ),
    )
    write(
        "05_packaging/README.md",
        product_header(
            "APD / SiP Layout",
            "APD / SiP Layout",
            "apd.exe（引擎实际由 allegro.exe 提供）",
            "APD 面向封装与基板：Die、Cavity、Wirebond、Flip-chip/Bump、Substrate、BGA 和 3D 堆叠。它复用 Allegro 的对象与 SKILL 基础，但设计对象和制造输出语义面向封装。",
            "`.mcm/.sip` 是设计数据库；Die、Bond Finger、Bond Wire、Bump、Ball、Cavity、Substrate 层和封装规则构成对象模型。工程通常依赖同目录的器件、ECO 和符号文件。",
            "本机 APD 启动框实测 4 档：Advanced Package Designer、APD Layout、APD Professional、APD Expert。历史实测用 APD Layout 打开 `fulladd_placed_swp.mcm`，读到 4 器件、18 网络、0 DRC。当前复核在无许可服务时选择产品后报 `No product licenses found`。",
            "输入：`.mcm/.sip` 与同目录工程、Die/BGA 定义、基板叠层、键合/凸点规则。输出：封装数据库、DRC/DFM、Gerber/IPC/STEP 等基板交付物。",
            "只复制 `.mcm` 可能打开空画布；必须带工程目录。封装 DRC 与板级 DRC 不是同一套规则。",
            "[APD 产品框](../evidence/screenshots/apd/01_apd_product_choices.png)、[封装视图](../evidence/screenshots/apd/03_apd_layout_fulladd.png)。",
        ),
    )
    write(
        "06_sigrity/README.md",
        product_header(
            "Sigrity Aurora / SystemSI / SystemPI / SystemTI / Topology Workbench",
            "Sigrity Aurora / SystemSI / SystemPI / SystemTI / Topology Workbench",
            "aurora.exe / SystemSI.exe / SystemPI.exe / SystemTI.exe / TopWb.exe",
            "Sigrity 产品线负责 SI、PI、热和互连模型。Aurora 与 PCB Editor 共享板级数据入口，SystemSI/PI/TI 面向系统级拓扑、PDN 和热分析，Topology Workbench 用于拓扑编辑和预仿真。",
            "输入通常从 `.brd`、`.dml`、S 参数、IBIS/IBIS-AMI、叠层材料和负载/边界条件组成；分析对象是网络、端口、拓扑、PDN、功耗场景和模型。输出是 S 参数、阻抗、眼图、IR Drop、热图和报告。",
            "Aurora 启动框实测 2 项：Sigrity Aurora PCB Analysis、Token (2)。SystemSI/TopWb 启动框实测 12 项；SystemPI 4 项；SystemTI 2 项（Celsius Studio Advanced/Advanced V8）。当前复核 Aurora 选择产品后报无许可，历史 Aurora 主界面曾枚举 13 个工作流但未完成求解。",
            "输入：板级/封装数据、材料、叠层、DC 网络、模型、激励、端口和边界条件。输出：S 参数、阻抗、眼图、IR Drop、热结果和模型文件。",
            "启动成功不等于可求解；Design Setup 缺失、模型缺失或求解器无许可都会让工作流停在中间态。必须保存 setup 和求解日志，不能只截图首页。",
            "[Aurora 产品框](../evidence/screenshots/aurora/04_aurora_products.png)、[历史工作流界面](../evidence/screenshots/aurora/05_aurora_main.png)。",
        ),
    )
    write(
        "07_library-and-data/README.md",
        """# 库、焊盘与数据库维护

这一组工具把“设计数据库”变成可复用库和可检查资产。它们不是主流程的替代品，但决定了设计能否被正确打开、复用和制造。

| 工具 | 入口 | 作用 | 输入 | 输出 | 本机状态 |
|---|---|---|---|---|---|
| Library Creator | `tools/lcclient/bin/libcreator.exe` | 建库、符号/封装库管理 | 库服务器/本地库、器件数据 | 库对象、索引 | 启动出现 `Connection Error`，工作区窗口存在但库连接未完成 |
| Padstack Editor | `padstack_editor.exe` | 焊盘栈和过孔定义 | 几何、钻孔、层参数 | `.pad` | 启动成功，默认 `Thru Pin`、`Mils`、`1` 位小数 |
| DB Doctor | `dbdoctor.exe` / `dbdoctor_ui.exe` | 数据库体检、修复、升级 | `.brd/.mcm` 副本 | 检查日志、修复副本 | CLI 样本检查 1 warning/0 errors；GUI 启动成功 |
| Free Viewer | `allegro_free_viewer.exe` | 只读查看 | `.brd` | 只读视图 | 启动成功，标题明确 `(Read only)` |
| Model Editor | `ModelEd.exe` | 模型编辑 | IBIS 等模型 | 模型文件 | 出现 PSpice Utility 产品框；无许可时进入 licensing error |
| Model Integrity | `modelintegrity.exe` | 模型语法/接口检查 | IBIS 等模型 | 检查报告 | 启动成功，含 Project Workspace/Validation Window |

## 关键注意事项

- 库路径和库服务器权限优先于“功能是否存在”。Library Creator 的连接错误说明工具能启动但业务服务未必可用。
- Padstack 的层映射、钻孔、阻焊/钢网参数会直接影响制造输出；修改焊盘栈后要刷新设计中的引用。
- DB Doctor 只在副本上运行；`-drc` 与 `-check_only` 的副作用不同。
- Viewer 只能证明数据库可读，不能证明设计可编辑或约束完整。

## 相关页面

- [焊盘与库](padstack-and-library.md)
- [数据库体检](database-health.md)
- [模型工具](model-tools.md)
""",
    )
    write(
        "08_manufacturing-exchange/README.md",
        """# 制造与数据交换

这一章覆盖 `share/pcb/batchhelp` 中的 CLI 工具及其产物。CLI 的共同优势是无需打开 GUI；共同风险是**退出码、日志和产物三者不一定一致**，因此必须同时记录。

## 已重跑的样本

样本为 `lab/_shared/samples/cds_routed_25.1.brd` 的副本，工作目录在 `evidence/runs/cli-*`，未修改安装样本。

| 用例 | 工具 | 结果 | 证据 |
|---|---|---|---|
| 数据库信息 | `dbstat -v -e` | 退出 0，输出 25.1 / USER / 版本号 | `evidence/runs/cli-dbstat/` |
| 设计摘要 | `report -v sum` | 退出 0，56 封装符号、4 层、534 drills | `evidence/runs/cli-report-sum/summary.txt` |
| BOM | `report -v bom` | 退出 0，CSV 表头与器件行 | `evidence/runs/cli-report-bom/bom.txt` |
| DRC | `report -v drc` | 退出 0 | `evidence/runs/cli-report-drc/drc.txt` |
| 逻辑视图 | `extracta -X -q` | 退出 0，生成 `design.xml` | `evidence/runs/cli-extracta/design.xml` |
| IPC-2581 | `ipc2581_out -l -b -d ...` | 退出 0，生成 XML | `evidence/runs/cli-ipc2581/design_ipc2581.xml` |
| IPC-356 | `ipc356_out` | 退出 0，stderr 记录成功生成 | `evidence/runs/cli-ipc356/design.ipc` |
| Gerber | `artwork` | 退出 1，四层均 `created with warnings` | `evidence/runs/cli-artwork/photoplot.log` |
| 钻孔 | `nctape` | 退出 0，生成 `design-1-4.drl` | `evidence/runs/cli-nctape/` |
| PDF | `pdf_out` | 退出 0，生成 `design.pdf` | `evidence/runs/cli-pdf/design.pdf` |
| IDX | `idx_out` | 退出 0，生成 `design.idx` | `evidence/runs/cli-idx/design.idx` |
| 工艺文件 | `techfile -w` | 退出 0，生成 `design.tcfx` | `evidence/runs/cli-techfile/design.tcfx` |
| DML | `brd2dml` | 退出 0，约 9 秒生成 `design.dml` | `evidence/runs/cli-brd2dml/design.dml` |
| DB Doctor | `-check_only` | 退出 1，1 warning/0 errors | `evidence/runs/cli-dbdoctor-check/` |
| 版本升级 | `allegro_uprev` | 退出 1，仍生成 `design_up.brd` | `evidence/runs/cli-uprev/` |

## 关键坑

- `artwork` 需要 cwd 下的 `art_param.txt`；本次只写了 `DEVICE_TYPE` 和 `OUTPUT_UNITS` 两行。
- 设计名含小数点时，`nctape` 输出名可能变为 `design-1-4.drl`。
- `dbdoctor` 和 `artwork` 的成功可能伴随非零退出码；要检查日志中的 warning/error 和实际产物。
- Gerber 的 DRC 过期、缺少 Photoplot Outline 属于设计数据问题，不能只看“文件存在”。

## 相关页面

- [Gerber 与钻孔](gerber-drill.md)
- [IPC/PDF/IDX/STEP](ipc-pdf-idx.md)
- [CLI 全量矩阵](cli-matrix.md)
""",
    )
    write(
        "09_collaboration-3d/README.md",
        """# 协作、3D 与迁移

## EDM / Pulse

安装清单包含 `Allegro X EDM and Pulse`。相关可执行文件包括 `EDMFlowManagerJRE.exe`、`pulsepreview.exe`、`pulsevcs64.dll` 等。它依赖工程库、账号、数据库和团队服务，不能仅凭启动器存在推断可用。

本机复核：直接启动 Flow Manager 没有形成可交互窗口；当前将其标为 `blocked/needs-service`，需要先确认 EDM/Pulse 服务端、工程库连接和账号配置。

## PCB 3D

PCB Editor 内有 `3D Canvas` / `3DX Canvas` 入口，独立工具包括 `pcb3d.exe` 和 `tools/3dviewer/3DVU.exe`。3D 输出的关键输入是板框、器件高度、3D 模型和坐标系；输出是 3D 视图、STEP/3D 交换或干涉检查结果。

本机复核：`pcb3d.exe` 直接启动没有保持窗口，`3DVU.exe` 出现系统错误对话框。结论是“需要带设计/模型的调用上下文”，不能把裸启动失败当成 3D 能力缺失。

## Design Migration

`DesignMigration.exe` 面向其他 PCB 数据迁移到 Allegro。迁移不是单纯格式转换：库、层、网络、约束和封装映射都要重建。输入源设计和转换配置，输出 Allegro 设计与迁移报告；必须在副本上执行并逐项核对。

## 证据边界

这三个方向的共同问题是“启动上下文”比“功能菜单”更重要。文档中把启动、服务连接、设计打开和实际任务分开记录，避免把工具存在误写成流程可用。
""",
    )


def build_overview_pages() -> None:
    write(
        "00_overview/README.md",
        """# 总览与阅读方式

本手册把本机 `Cadence OrCAD X and Allegro X 25.1` 当作一套“可调用的设计系统”来写，而不是只做产品介绍。每个功能都尽量回答四个问题：

1. 它解决什么问题。
2. 它接受什么设计对象、文件或参数。
3. 它产生什么对象、文件或可见状态。
4. 自动化调用时会在哪里失败，如何留下证据。

## 先看什么

| 目标 | 入口 |
|---|---|
| 快速了解全家桶 | [架构与产品线](architecture.md) |
| 看数据和文件怎么流动 | [数据流](data-flow.md) |
| 查某个功能 | [功能目录](../../catalog/features.csv) 或 HTML 门户 |
| 查编辑器命令 | [命令目录](../../catalog/commands.csv) |
| 查 SKILL 名称 | [SKILL 目录](../../catalog/skill-functions.csv) |
| 查 CLI 工具 | [CLI 目录](../../catalog/cli-tools.csv) |
| 查启动与许可 | [许可与启动门禁](licensing.md) |
| 查实测状态 | [实测矩阵](../evidence/results.csv) |
| 设计 MCP/批处理 | [自动化](../10_automation/README.md) |

## 本机事实

| 项 | 值 |
|---|---|
| 安装名 | Cadence OrCAD X and Allegro X 25.1 |
| 文件版本 | 25.1-2025 |
| GUI 版本 | 25.1-2025-P001 |
| 安装根 | `D:\\software\\Cadence\\SPB_25.1` |
| 许可环境 | `CDS_LIC_FILE=5280@localhost` |
| 复核时许可端口 | 未监听（2026-11-24） |
| 产品组 | Allegro X、Allegro X EDM/Pulse、APD、OrCAD X、Capture CIS、PSpice |

## 证据标记

- `[实测]`：在本机运行过，能看到窗口、日志或产物。
- `[官网]`：来自 Cadence 公开产品页/公开资料。
- `[本机文档]`：来自安装目录的 batchhelp、tgf、PDF 或样本。
- `[推断]`：由命名、帮助或对象结构推导，未完成独立验证。
- `indexed`：已进入索引，尚不等于功能已验证。
- `blocked`：当前环境或输入不足，保留原始错误。

## 重要边界

本机没有 Virtuoso、Innovus、Spectre 等 IC 设计产品；本书不把它们写成“本机可用”。也不通过修改 license 文件、绕过校验或猜测未公开参数来制造“成功”。
""",
    )
    write(
        "00_overview/architecture.md",
        """# 架构与产品线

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
""",
    )
    write(
        "00_overview/data-flow.md",
        """# 数据流与接口链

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
""",
    )
    write(
        "00_overview/licensing.md",
        """# 许可与启动门禁

## 观察到的产品选择

| 产品 | 本机对话框条目 | 备注 |
|---|---|---|
| Capture/CIS | 13 项，含 OrCAD X Capture / Capture and CIS / PSpice Designer 等 | 对话框标题 `25.1 Capture CIS Product Choices` |
| Allegro PCB Editor | 5 项，含 Enterprise、X Designer Plus、X Artist、X Designer、X Venture | 选择后进入 Start Page |
| OrCAD X/Presto | 3 项：Standard、Professional、Professional Plus | 标题 `Cadence Product Choices` |
| APD | 4 项：Advanced Package Designer、APD Layout、APD Professional、APD Expert | `apd.exe` 复用 Allegro 引擎 |
| Aurora | 2 项：PCB Analysis、PCB Analysis Token (2) | Token 是并发语义 |
| SystemSI/TopWb | 12 项，含 Advanced SI II、Sigrity Enterprise、SystemSI Suite | TopWb 启动框 |
| SystemPI | 4 项：Advanced PI II、Celsius Advanced PTI、SystemPI Token(6)、SystemPI 选项 | TopWb 启动框 |
| SystemTI | 2 项：Celsius Studio Advanced、Advanced V8 | TopWb 启动框 |
| Router | 历史记录 24 项 | 档位按容量/选项 |

## 当前环境状态

2026-11-24 复核：

- `Test-NetConnection localhost:5280` 失败，端口未监听。
- Allegro 产品框可以选择 Enterprise 并进入 Start Page。
- Aurora 在选择产品后弹出 `ERROR(SPMHSY-50): No product licenses found, exiting.`
- APD 在选择产品后弹出同类错误，错误文本指向 `apd -product help`。

因此当前“启动器/产品枚举”是可达的，“实际打开并运行设计”是 blocked。11 月 19 日的历史会话有成功证据，但不应覆盖当前环境状态。

## 自动化建议

1. 启动前检查 `CDS_LIC_FILE` 和目标端口。
2. 启动后先识别产品选择窗口，不要盲目发送后续命令。
3. 记录选择项、是否勾选 default、错误对话框的完整文本。
4. 产品选择后若出现无许可错误，立即标记 `blocked`，不要继续假装设计已打开。
5. 不在自动化中修改 license 文件或伪造 feature。

参见 [自动化安全](../10_automation/safety-concurrency.md)。
""",
    )
    write(
        "00_overview/file-formats.md",
        """# 文件格式地图

| 扩展名 | 用途 | 生产/消费方 | 关键注意 |
|---|---|---|---|
| `.brd` | Allegro PCB 数据库 | PCB Editor、CLI | 二进制数据库，不能按文本编辑 |
| `.mcm` / `.sip` | APD/SiP 封装数据库 | APD/SiP | 依赖同目录工程和库 |
| `.dsn` | Capture 原理图数据库 | Capture | 与 SPECCTRA `.dsn` 同名不同格式 |
| `.opj` | OrCAD 工程 | Capture/PSpice | 工程路径和依赖要一起移动 |
| `.dra/.psm/.pad` | 符号、封装、焊盘栈 | PCB/APD/库工具 | 版本与库路径敏感 |
| `.dml` | Sigrity 设计模型 | brd2dml/Sigrity | 不是完整设计数据库 |
| `.dsn` (SPECCTRA) | Router 输入 | PCB Editor → Router | 通过专用导出得到 |
| `.rte/.ses/.wir` | Router 结果/检查点 | Router → PCB | 回灌后重跑 DRC |
| `.art` | Gerber | artwork | 每层一个文件，检查层配置 |
| `.drl` | Excellon 钻孔 | nctape | 检查刀具表、孔数、文件名 |
| `.xml` | IPC-2581 或 extracta | ipc2581_out / extracta | 同名 XML 语义不同 |
| `.ipc` | IPC-356 测试网表 | ipc356_out | 用于裸板测试 |
| `.idx` | IDX 机械交换 | idx_out | 结构/热设计 |
| `.step/.stp` | 3D 交换 | step_out/pcb3d | 单位和器件模型 |
| `.tcfx` | 工艺/约束 | techfile | 导入前做差异审查 |

## 识别原则

先看**谁生产、谁消费、上下文是什么**，再看扩展名。扩展名只能提示格式，不能单独证明语义。例如 `.dsn`、`.xml`、`.log` 在不同产品里有不同含义。

完整机器可读表见 [file-formats.csv](../../catalog/file-formats.csv)。
""",
    )
    write(
        "00_overview/evidence-method.md",
        """# 证据方法

## 一个用例至少保留什么

1. 输入副本路径和 SHA-256。
2. 产品/应用/版本/产品档位。
3. 完整命令或 GUI 操作序列。
4. stdout、stderr、GUI 错误文本或截图。
5. 退出码、耗时、期望产物与实际产物。
6. 产物大小/哈希和失败解释。

## 状态定义

| 状态 | 含义 |
|---|---|
| verified | 在本机执行并观察到期望结果/产物 |
| partial | 启动了或完成一部分，但未达到完整目标 |
| blocked | 许可、服务、输入或求解器阻断，已保留错误 |
| not-applicable | 内部组件/安装器/不适用于当前范围 |
| indexed | 只进入目录，尚未独立实测 |

## 本手册的证据层次

- **产品级**：启动框、主窗口、版本、许可错误。
- **功能级**：样本设计上的读写、分析、导出或报告。
- **接口级**：CLI 参数、SKILL 返回值、文件格式和错误码。
- **回归级**：同一输入重复运行后的产物差异。

## 不能做的推断

- 看到菜单项，不等于该档位有许可。
- 看到产品框，不等于能打开设计。
- 生成了空文件，不等于导出成功。
- 退出码为 0，不保证内容完整；退出码非 0，也可能已生成可用文件。
- 启动器是壳，不代表引擎在壳进程里。
""",
    )
    write(
        "00_overview/glossary.md",
        """# 术语表

| 术语 | 含义 |
|---|---|
| 产品档位 | 启动器里按 license 选择的能力集 |
| Feature | FlexNet 可签出的许可特性 |
| Token | 按并发数计费的许可单位 |
| `-nograph` | 伪无界面，不等于一定可批处理 |
| SKILL | Cadence 的 Lisp 风格脚本语言，Allegro 对象通过 `axl*` 访问 |
| DSN | 可能是 Capture 原理图库，也可能是 SPECCTRA 交换文件 |
| RTE/SES | Router 走线结果/会话交换 |
| Fanout | 为高密度器件生成 escape 走线/过孔 |
| Pass | Router 的一轮扇出/布线/清理迭代 |
| DML | Sigrity 设计模型 |
| IPC-2581 | 板级制造数据交换格式 |
| IPC-356 | 裸板测试网表 |
| Cline | Allegro 走线对象 |
| Shape | 铜皮/平面/禁止区等区域对象 |
| Constraint | 间距、物理、电气、区域等规则 |
| dbid | SKILL 返回的对象句柄 |
| Artifact | 一次任务生成的文件或可验证结果 |
""",
    )


def build_capture_pages() -> None:
    write(
        "01_capture/workspace-and-project.md",
        """# 工程、页面与工作区

## 输入

- `.opj` 工程文件：串联设计、库、仿真设置和输出目录。
- `.dsn` 设计数据库：真正保存原理图页和连接。
- 库文件/库服务器、封装映射、CIS 数据库。

## 输出

- 工程会话和缓存文件。
- 设计页、层次块、器件/网络对象。
- 后续网表目录和 BOM。

## 自动化注意

Capture 的产品选择框在启动时出现，先于脚本执行。若用脚本自动化，必须先处理产品框，再打开工程。不要把 `.opj` 当作可单独复制的文本配置；移动工程时连同 `.dsn`、`.OLB`、库路径和输出目录一起移动。

## 本机观察

`Capture.exe` 启动后弹出 13 项产品选择；选择 OrCAD X Capture/CIS 后曾出现主窗口无响应。这一状态说明“产品框可控”与“主工作区可自动化”是两个独立验收点。
""",
    )
    write(
        "01_capture/schematic-editing.md",
        """# 原理图编辑

## 器件与连接

| 操作 | 输入 | 输出 | 注意 |
|---|---|---|---|
| 放置器件 | 库符号、器件属性 | 器件实例 | 参考位号必须唯一 |
| 导线 | 引脚坐标、网络名 | 电气连接 | 避免隐式短接和悬空 |
| 总线 | 总线名、成员 | 总线连接 | 成员命名规则要一致 |
| 网络标签 | 网络名 | 跨页连接 | 网络名是 PCB 约束的入口 |
| 层次块/端口 | 子页、端口定义 | 层次化网表 | 端口方向必须匹配 |
| 电源/地符号 | 电源网络 | 全局网络 | 同名电源会合并 |

## 设计意图

原理图不是“画线”，而是建立可被网表、仿真和 PCB 共同理解的对象图。网络名、器件值、封装名、差分对命名和 DNP/变体属性都属于接口数据。

## 常见失败

- 器件库找到了符号，但没有封装名。
- 网络标签只在页内生效，跨页没有连接。
- 层次端口方向错误，ERC 通过但网表拓扑不对。
- 复制工程后 CIS 数据库连接失效。
""",
    )
    write(
        "01_capture/libraries-and-cis.md",
        """# 库与 Capture CIS

## 本地库

符号库（`.olb`）提供原理图符号，封装库提供 PCB footprint。二者通过器件属性/映射关联。库版本和路径变化会让工程打开时出现缺件或替代符号。

## CIS

CIS 在 Capture 上增加器件信息系统：器件号、厂商、料号、封装、供应链和 BOM 字段。它通常依赖 ODBC/数据库和配置。

## 输入输出

| 功能 | 输入 | 输出 | 注意 |
|---|---|---|---|
| 库符号选择 | `.olb`、库索引 | 器件实例 | 不要只看符号名，核对 pin map |
| CIS 搜索 | 数据库连接、字段 | 器件及属性 | 连接失败时本地库仍可用 |
| 属性维护 | 器件属性、模板 | BOM/CIS 字段 | 字段名要匹配下游模板 |
| 库更新 | 新库/版本 | 工程引用 | 先做差异与备份 |

## 自动化

库和 CIS 自动化通常依赖 Capture 的 Tcl/脚本接口或数据库本身。任何批量属性修改都要记录修改前后差异，并在副本工程上运行 ERC/网表。
""",
    )
    write(
        "01_capture/netlist-bom-erc.md",
        """# 网表、BOM、ERC 与交叉探测

## 顺序

1. 完成器件、连接、层次和封装映射。
2. 运行 ERC，处理悬空、驱动冲突和端口问题。
3. 生成目标工具网表（Allegro/PSpice/其他）。
4. 生成 BOM，检查 DNP、替代料和分组。
5. 与 PCB 建立交叉探测，核对器件/网络。

## 网表输出

Allegro 常见输出是 `pstxnet.dat`、`pstxprt.dat`、`pstchip.dat` 等。它们是 PCB 导入和 ECO 的输入，不是普通日志。器件封装名、参考位号和网络名必须与 PCB 端一致。

## ERC 与 DRC 的区别

ERC 检查原理图的电气意图；DRC 检查 PCB 的物理/电气规则。ERC 通过不代表 PCB 可制造，PCB DRC 通过也不代表原理图没有逻辑问题。

## 交叉探测

需要 Capture 与 PCB 的 design name/网表状态一致。自动化时应记录当前选中的器件/网络和两端窗口标题，避免在错误设计上高亮。

## 证据

本机样本工程位于 `lab/_shared/samples/FullAdder/`，包含 `.DSN`、`.opj`、`.OLB` 和 Allegro/APD 子目录，可作为课程式复现输入。
""",
    )
    write(
        "02_pspice/analyses.md",
        """# PSpice 分析类型

| 分析 | 目的 | 关键输入 | 主要输出 | 常见坑 |
|---|---|---|---|---|
| Bias Point | 静态工作点 | DC 源、模型 | 节点电压/支路电流 | 浮空节点、未收敛 |
| DC Sweep | 直流转移特性 | 扫描源、范围、步长 | DC 曲线 | 范围过大导致模型失真 |
| AC Sweep | 小信号频响 | AC 源、频率范围/点数 | 幅频/相频 | 未设置 AC magnitude |
| Time Domain | 瞬态响应 | 瞬态源、停止时间、步长 | 时域波形 | 步长过大漏尖峰 |
| Noise | 噪声谱 | 输出节点、参考源、带宽 | 噪声曲线 | 参考源不明确 |
| Temperature/Sweep | 温度/参数变化 | 温度列表、参数范围 | 多组波形 | 结果文件过大 |

## 输出契约

`.out` 是文本结果，波形数据通常由专用格式保存。批处理回归应固定：模型版本、温度、初始条件、随机种子和测量函数。
""",
    )
    write(
        "02_pspice/advanced-analysis.md",
        """# PSpice Advanced Analysis

## 能力

- **Sensitivity**：识别对目标影响最大的设计变量。
- **Optimizer**：在目标和约束下调整设计变量。
- **Monte Carlo / Worst Case**：评估容差分布、良率和边界。
- **Smoke**：按降额规则检查器件电压、功率、电流和温度应力。

## 输入与输出

| 功能 | 输入 | 输出 | 副作用 |
|---|---|---|---|
| 灵敏度 | 变量、目标、范围 | 排序/相关系数 | 需要大量仿真 |
| 优化 | 变量、目标、约束、初始值 | 最优参数与波形 | 可能修改设计变量 |
| 蒙特卡洛 | 分布、样本数、性能指标 | 良率、直方图、统计 | 运行时间长 |
| Smoke | 降额规则、应力模型 | 违规清单 | 依赖工况和模型 |

## 注意

高级分析不是“点一下就有结论”。必须记录变量边界、分布、随机种子、样本数、收敛失败和所用的器件模型。任何会改写设计变量的运行都在副本上进行。
""",
    )
    write(
        "02_pspice/automation.md",
        """# PSpice 自动化

## 可行路线

1. **网表/批处理**：用 `.cir` 或导出的网表交给 PSpice 命令入口，固定分析卡和输出。
2. **Capture 工程脚本**：批量改属性、生成网表、启动仿真。
3. **波形后处理**：解析 `.out`/波形数据，计算测量指标。
4. **模型检查**：先用 Model Integrity/Model Editor，再进入通道仿真。

## 不建议的路线

- 依赖 GUI 的当前选中波形作为唯一结果来源。
- 在没有记录模型版本和随机种子的情况下比较蒙特卡洛结果。
- 把 PSpice 的 `.dsn` 当作 SPECCTRA 设计输入。

## 最小回归包

```text
input/
  design.opj
  design.dsn
  models/
run/
  design.cir
  design.out
  measurements.csv
  stdout.txt
  stderr.txt
  result.json
```

当前复核没有可签出的 PSpice 许可，实际求解状态为 blocked；历史样本和产品帮助仍可用于建立脚本骨架。
""",
    )


def build_pcb_pages() -> None:
    write(
        "03_pcb-editor/data-model.md",
        """# 数据模型与对象访问

## 对象层次

```text
Design
 ├─ Components（REFDES、device、footprint、layer、placement）
 ├─ Nets（pins、clines、vias、ratsnest）
 ├─ Shapes（copper、keepout、plane）
 ├─ Constraints（spacing/physical/electrical/region）
 ├─ DRC errors
 └─ Layers / Subclasses / Texts / Symbols
```

## SKILL 访问

常用入口：

- `axlDBGetDesign()`：设计对象。
- `axlDBGetDesign()->components` / `->nets`：列表属性。
- `axlDRCGetCount()` / `axlDRCUpdate()`：DRC 状态。
- `axlDBCreateText()`、`axlDeleteObject()`：写测试的最小对象。

## 类型坑

SKILL 的属性常返回 list，不是 string。格式化必须用 `%L`；用 `%s` 会报 `argument #2 should be a string` 并中断脚本。单个失败查询用 `errset` 包裹，否则整批探针会停在第一处异常。

## 实测结果

`cds_routed_25.1.brd` 读到 56 components、110 nets、0 DRC；`fulladd_placed_swp.mcm` 读到 4 components、18 nets、0 DRC。桥接测试能创建/删除文本，证明读写对象模型可用。
""",
    )
    write(
        "03_pcb-editor/setup-and-stackup.md",
        """# 板框、叠层与设计参数

## 输入

板框轮廓、层数、材料、厚度、铜厚、介质、阻抗目标和制造能力。

## 输出

叠层截面、层类型、参考平面、阻抗模型基础，以及后续 Gerber/钻孔/Sigrity 使用的物理参数。

## 自动化注意

- 叠层变化会改变阻抗、回流和制造输出，必须记录版本。
- `Cross-section` 和 `Design Parameters` 是不同对象；不要只改显示层。
- 叠层中的 plane/routing 类型要与 Router/制造层映射一致。

## 常见错误

- 只有 4 层显示，没有真正的参考平面。
- 叠层厚度与实际板厂能力不符。
- DRC 对旧叠层仍然显示“通过”，但制造数据已过期。
""",
    )
    write(
        "03_pcb-editor/placement-routing.md",
        """# 布局、扇出与布线

## 正常顺序

1. 器件放置与板框/禁布区检查。
2. 网络分类、差分对、等长组和约束。
3. 关键器件手工/半自动布局。
4. Fanout（BGA/高密度器件优先）。
5. 交互布线或导出 Router。
6. 平滑、等长、测试点和铜皮。
7. DRC 与制造输出。

## 输入输出

| 功能 | 输入 | 输出 | 风险 |
|---|---|---|---|
| 放置 | 器件、板框、布局规则 | 位置/旋转/层 | 后续不可布或热冲突 |
| Fanout | 器件、via/grid 规则 | escape 走线/过孔 | 占通道，影响自动布线 |
| 交互布线 | 网络、层、线宽/间距 | Cline/Via | 推挤改变邻线 |
| 自动布线 | DSN、规则 | RTE/SES | 回灌后 DRC 可能失败 |
| 平滑 | 走线拓扑、平滑规则 | 合并/45°/倒角 | 改变长度和参考层 |
| 等长 | 目标长度/相位 | 蛇形/延迟线段 | 回流路径未必同步 |

## Router 实测

历史 `lesson1.dsn` 运行 fanout→route→clean，最终 100% 连通、176 vias、CPU 3 秒；冲突从 474 单调下降到 0，但中间有 Fail。详见 `lab/demo/specctra-trace/RESULTS.md`。
""",
    )
    write(
        "03_pcb-editor/constraints.md",
        """# 约束管理

## 规则族

| 族 | 典型项 | 影响 |
|---|---|---|
| Spacing | line-line、line-shape、via-pin | 几何间距 |
| Physical | 线宽、neck width、via list | 可制造性与阻抗 |
| Electrical | stub、via count、total etch length | 高速拓扑 |
| Differential | primary gap、uncoupled length、neck gap | 差分完整性 |
| Region/Class | 区域覆盖、网络类 | 规则优先级 |

## 输入输出

输入是网络/器件/区域和规则值；输出是 Constraint Manager 数据库、DRC 依据和 `techfile` 导出内容。

## 注意

- 约束的优先级和区域覆盖容易相互矛盾。
- 从 `techfile` 导入规则前要先做差异审查。
- 只改 DRC 显示而没更新规则，会让报告和真实设计脱节。
- 高速规则应与叠层、参考平面和回流路径一起验证。
""",
    )
    write(
        "03_pcb-editor/copper-and-highspeed.md",
        """# 铜皮、平面与高速设计

## 铜皮/平面

动态铜会根据避让规则更新，静态铜不会。输出前要检查孤岛、热焊盘、优先级、挖空和负片平面。

## 高速设计

关键不是“画成差分/蛇形”，而是同时控制：

- 参考平面连续性和跨分割。
- 差分对间距、耦合长度、neck 区域。
- 过孔 stub、回流过孔和层切换。
- 目标长度/相位与实际拓扑一致。
- 叠层/材料与目标阻抗一致。

## 自动化检查

SKILL 可读取网络/走线/过孔和 DRC，但阻抗/回流需要 Sigrity 或专门分析工作流。GUI 自动化只能“发命令”，不能替代求解器。
""",
    )
    write(
        "03_pcb-editor/drc-testpoint-dfm.md",
        """# DRC、测试点与 DFM

## DRC

输入：设计几何、层、约束和豁免。输出：DRC 标记、计数、报告。`axlDRCUpdate()` 可更新；批量 CLI `report -v drc` 可生成文本报告。

本机 `report -v sum` 明确显示 `DRC State: OUT OF DATE`，同时 `DRC Errors: 0`；这说明 DRC 计数为零并不等于规则已重新计算。

## 测试点

测试点会占用布线通道，并影响夹具/测试覆盖率。自动化应先确认网络、测试点规则和可访问面，再添加。

## DFM

DFM 检查制造能力：最小线宽/间距、阻焊、钻孔、板边、丝印等。DFM 通过不等于电气 SI/PI 通过。
""",
    )
    write(
        "03_pcb-editor/manufacturing.md",
        """# 制造输出

## 输出清单

| 产物 | 工具 | 前置 | 验证 |
|---|---|---|---|
| Gerber `.art` | artwork | `art_param.txt`、film/层配置 | 层数、单位、孔径、负片 |
| Excellon `.drl` | nctape | 钻孔/精度 | 孔数、刀具表、文件名 |
| IPC-2581 `.xml` | ipc2581_out | BOM/网络/叠层选项 | XML 可解析、内容开关 |
| IPC-356 `.ipc` | ipc356_out | 网络/测试信息 | 文件非空、网络可读 |
| PDF | pdf_out | 层/装配配置 | 位号、板框、比例 |
| IDX | idx_out | 板框/器件 | 机械坐标 |

## 本机样本结果

- `artwork` 生成 TOP/GND/VCC/BOTTOM 四层，均带 warning；原因是 DRC 过期、缺少 Photoplot Outline。
- `nctape` 生成 534 孔，输出名 `design-1-4.drl`，说明设计名的小数点会影响命名。
- `ipc2581_out` 生成 XML；`brd2dml` 生成 DML。

## 不要做的事

不要修改安装样本后直接导出；不要在 DRC 过期时把 Gerber 当作已签核交付；不要把空文件当作成功。
""",
    )
    write(
        "03_pcb-editor/import-export.md",
        """# 导入、导出与 ECO

| 方向 | 格式 | 入口 | 关键注意 |
|---|---|---|---|
| 导入 | Capture 网表/ECO | Logic/Netlist | 先备份，检查参考位号/封装冲突 |
| 导入 | IPC-2581 | `ipc2581_in` | 层映射、网络恢复 |
| 导入 | ODB++ | `odbpp_in` | 层/网络/器件命名 |
| 导入 | DXF/IDF/IDX | `dxf2a`/`idf_in`/`idx_in` | 单位、坐标系、板框 |
| 导出 | DSN | Router 导出 | 不是 Capture `.dsn` |
| 导出 | IPC/PDF/IDX/STEP/DML | 制造/分析 CLI | 依次检查产物 |
| 导出 | `techfile` | 约束/叠层 | 导入前做差异审查 |

导入后至少检查：器件数、网络数、层数、板框、封装缺失、DRC 状态和网络连通性。导出后至少检查：文件大小、关键字段、日志 warning 和打开回读。
""",
    )
    write(
        "03_pcb-editor/automation.md",
        """# PCB Editor 自动化

## 已验证

- SKILL 只读探针：56 components / 110 nets / 0 DRC。
- TCP 桥：ping 16 ms、对象计数、首器件 R5、创建/删除文本成功。
- GUI：产品框 5 项，Enterprise 进入 Start Page。

## 未验证/受限

- `-nograph -b` 传统批处理曾因无许可失败。
- 当前许可端口未监听，无法打开设计重跑 DRC。
- 引脚交换、自动布局、等长、测试点等交互命令只做了菜单/命令级盘点。

## 路线选择

| 需求 | 路线 |
|---|---|
| 读对象/计数 | SKILL 探针或 TCP 桥 |
| 写少量对象 | SKILL + 事务/清理 |
| 制造输出 | CLI |
| 交互布线/DRC | GUI + 命令窗口 |
| 长期服务 | 常驻 GUI + TCP helper |
""",
    )
    write(
        "04_router/workflow.md",
        """# Router 工作流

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
specctra.exe design.dsn -do trace.do -quit -s trace_monitor.sts
```

必须记录产品选择、`.do` 回显、`.sts` 报告、`.wir` 检查点和退出码。当前复核直接启动 `specctra.exe` 未保持窗口，历史成功证据仍可用于脚本设计。
""",
    )
    write(
        "04_router/do-language.md",
        """# SPECCTRA `.do` 脚本

## 最小骨架

```text
unit mil
rule pcb (clearance 7 (type wire_wire))
rule pcb (width 7)
grid smart (via 1)(wire 1)
fanout 5
route 25
clean 2
route 50 16
clean 4
write routes final.rte
report status final.sts
```

## 语义

- `fanout` 先为高密度器件生成 escape。
- `route` 参数控制迭代/轮数；冲突不一定单调，但趋势应下降。
- `clean` 减少过孔、整理拓扑，也可能产生失败。
- `write routes` 是回灌输入；`report status` 是证据。
- `bestsave` 只在结果变好时写检查点，不能把文件写入次数当作 pass 数。

## 注意

`.do` 参数强依赖设计规则和产品档位。先用小样本、短轮数验证命令语法，再扩到大板。
""",
    )
    write(
        "05_packaging/data-model-and-interconnect.md",
        """# APD/SiP 数据模型与互连

## 对象

| 对象 | 作用 | 输入 | 输出 |
|---|---|---|---|
| Die | 裸片/堆叠 | Die 定义、坐标/朝向 | 3D 堆叠 |
| Bond Finger | 键合指 | 基板/封装层 | 键合目标 |
| Bond Wire | 引线键合 | pad/finger、线弧参数 | Wirebond 几何 |
| Bump/RDL | Flip-chip 互连 | bump map、die pad | 凸点/RDL |
| Ball/BGA | 球阵列 | ball map、间距 | 封装引脚 |
| Cavity | 腔体 | 叠层、开口 | 3D 腔体 |

## 输入输出契约

封装工程需要同目录的器件、ECO、符号和库。只拿 `.mcm` 可能空画布。输出不仅是数据库，还包括基板制造、装配和 3D 交换。

## 注意

- Die 朝向、原点和 bond pad 命名必须一致。
- 键合线弧/跨线/间距是 DRC 主要来源。
- Bump/BGA 阵列与 escape 需要协同。
- 封装规则与板级规则不能直接互换。
""",
    )
    write(
        "06_sigrity/workflows.md",
        """# Sigrity 工作流与求解边界

## Aurora 工作流

历史界面的 13 项：Virtual Proto、Design Setup、Impedance、Coupling、Crosstalk、Reflection、Return Path、IR Drop、DC Resistance、Power Inductance、Thermal、Topology Extraction、Interconnect Model Extraction。

## 正常顺序

1. 准备材料、叠层、DC 网络、器件、XNet、差分对。
2. 确认参考平面、端口和激励。
3. 运行目标工作流。
4. 保存 setup、求解日志、结果和模型版本。
5. 与设计版本/规则版本绑定。

## 输入输出

| 工作流 | 输入 | 输出 |
|---|---|---|
| Impedance | 叠层、材料、网络、参考平面 | 阻抗曲线/报告 |
| Coupling/Crosstalk | 网络、间距、激励 | 耦合/串扰 |
| IR Drop/DC Resistance | DC 网络、电流、铜皮 | 压降/电阻 |
| Thermal | 功耗、材料、边界条件 | 温度分布 |
| Topology Extraction | 网络、叠层 | 拓扑/S 参数/DML |

## 当前状态

Aurora 启动框可枚举 2 个产品项，但当前无许可，选择后退出。历史主界面只完成了工作流枚举，没有完成求解；因此阻抗/IR Drop 的实际数值能力仍标为 `partial/blocked`，不能编造结果。
""",
    )
    write(
        "07_library-and-data/padstack-and-library.md",
        """# Padstack 与库

## Padstack Editor

本机启动成功，默认 `Thru Pin`、单位 `Mils`、1 位小数。它定义焊盘、钻孔、阻焊、钢网、过孔栈等。

输入：层、形状、尺寸、钻孔/镀覆、阻焊/钢网规则。输出：`.pad` 和设计中的 padstack 引用。

注意：修改焊盘后，已有设计需要 refresh padstack；层映射错误会在 Gerber/钻孔暴露。

## Library Creator

本机出现 `Connection Error`，同时存在 `Allegro ECAD-MCAD Library Creator` 工作区窗口。说明客户端能启动，但库服务/连接未完成。

自动化必须先验证库服务器、账号和路径，再操作库对象；不能把“窗口出现”当作库可用。
""",
    )
    write(
        "07_library-and-data/database-health.md",
        """# 数据库体检

## DB Doctor

CLI 样本：

```powershell
dbdoctor.exe -check_only -no_backup design.brd
```

结果：`1 warnings, 0 errors detected, 0 errors could be fixed.`；同时提示 `Run batch DRC to correctly regenerate DRC errs.`。退出码为 1，所以不能用 0/1 简单判断“好坏”。

修复模式 `-drc -outfile ...` 会产生新文件；必须在副本上执行并对比前后数据库。

## 升级

`allegro_uprev.exe design.brd design_up.brd` 生成升级副本。旧板在 25.1 直接打开可能静默回到 Start Page，先升级副本是稳妥路径。

## Viewer

`allegro_free_viewer.exe` 启动标题带 `(Read only)`，适合做只读检查；不能替代编辑器的保存/约束验证。
""",
    )
    write(
        "08_manufacturing-exchange/gerber-drill.md",
        """# Gerber 与钻孔

## Artwork

输入 `.brd` + cwd 下 `art_param.txt` + film/层配置。最小参数：

```text
DEVICE_TYPE = GERBER_RS274X
OUTPUT_UNITS = INCH
```

样本生成 TOP/GND/VCC/BOTTOM 四层，日志有 DRC 过期、缺少 Photoplot Outline 等 warning。warning 不等于文件无效，但必须让设计负责人签核。

## nctape

输入 `.brd`，输出 Excellon `.drl` 和 `ncdrill.log`。样本 534 孔：13 mil 390、35 mil 80、36 mil 10、42 mil 50、96 mil NPTH 4。

注意：设计名的小数点会改变输出名；精度/单位/刀具表要与板厂确认。
""",
    )
    write(
        "08_manufacturing-exchange/ipc-pdf-idx.md",
        """# IPC、PDF、IDX、STEP 与 DML

| 产物 | 工具 | 输入 | 输出 | 注意 |
|---|---|---|---|---|
| IPC-2581 | `ipc2581_out` | `.brd` + `-l -b -d -n -p -k -O -I -S` | XML | 选项决定内容完整度 |
| IPC-356 | `ipc356_out` | `.brd` | `.ipc` | 裸板测试 |
| PDF | `pdf_out` | `.brd` + `-o -r` | PDF | 检查位号/板框 |
| IDX | `idx_out` | `.brd` + `-o` | `.idx` | 机械/热交换 |
| STEP | `step_out` | 设计 + 3D 配置 | STEP | 单位/模型完整性 |
| DML | `brd2dml` | `.brd` | `.dml` | Sigrity 输入，非完整设计 |

样本重跑均已生成对应文件；具体命令和证据见 [制造总览](README.md)。
""",
    )


def build_automation_pages() -> None:
    write(
        "10_automation/README.md",
        """# 自动化总览

## 目标

让后续 AI/脚本可以可靠地：

1. 发现本机产品和能力。
2. 选择正确的 GUI/CLI/SKILL 路线。
3. 在副本上执行任务。
4. 从结构化结果判断成功、部分成功还是 blocked。
5. 保留可复现证据。

## 四种路线

| 路线 | 适用 | 优点 | 主要风险 |
|---|---|---|---|
| GUI 自动化 | 启动器、交互命令、无 CLI 的工作流 | 覆盖广 | 控件树不稳定、弹窗异步 |
| CLI 子进程 | 制造、报告、转换 | 可并行、易记录 | 退出码与产物可能不一致 |
| SKILL | PCB Editor/APD 对象读写 | 结构化、可精细控制 | 常驻 GUI、类型/版本敏感 |
| TCP 桥 | 外部程序长期控制 SKILL 会话 | 不需要每次操作界面 | 端口/路径/超时/并发 |

## 推荐入口

- [GUI 自动化](gui-automation.md)
- [CLI 自动化](cli-automation.md)
- [SKILL 与 TCP 桥](skill-bridge.md)
- [MCP 契约](mcp-contract.md)
- [安全、并发与证据](safety-concurrency.md)
- [调用配方](cookbook.md)

## 当前环境

本机 2026-11-24 的 `5280@localhost` 未监听；产品框可枚举但实际会话可能 blocked。自动化必须先探测许可，再决定是否启动重型 GUI 任务。
""",
    )
    write(
        "10_automation/gui-automation.md",
        """# GUI 自动化

## 启动前

- 确认 executable 路径和版本。
- 确认 `CDS_LIC_FILE` 与许可端口。
- 为目标会话准备独立工作目录和设计副本。
- 记录当前所有 Cadence 窗口，避免把旧窗口当作新会话。

## 产品选择

对话框标题和控件树因产品而异：

| 入口 | 标题 | 列表 |
|---|---|---|
| `allegro.exe` | `Cadence 25.1 ALLEGRO Product Choices` | 5 项 |
| `apd.exe` | `Cadence 25.1 ALLEGRO Product Choices` | 4 项 |
| `aurora.exe` | `25.1 Sigrity Aurora Product Choices` | 2 项 |
| `Capture.exe` | `25.1 Capture CIS Product Choices` | 13 项 |
| `orcadx.exe` | `Cadence Product Choices` | 3 项 |
| `SystemSI.exe` / `TopWb.exe` | `Cadence Topology Workbench Product Choices` | 12 项 |
| `SystemPI.exe` | 同上 | 4 项 |
| `SystemTI.exe` | 同上 | 2 项 |
| `ModelEd.exe` | `25.1 PSpice Model Editor Product Choices` | 5 项 |

## 操作策略

1. 用窗口标题定位对话框，不用固定坐标。
2. 优先用 AX list item；AX 不支持点击时用键盘/坐标兜底。
3. 选择后等待主窗口或错误框出现；不要立刻发送菜单命令。
4. 记录产品名、是否勾选 default、错误文本。
5. 关闭所有测试窗口，避免占用 token 和文件锁。

## 当前证据

本轮复核已读取 Capture、PCB Editor、OrCAD X、Aurora、APD、SystemSI/PI/TI、Model Editor 的产品框；Aurora/APD 无许可错误被保留。详见 [GUI 冒烟证据](../evidence/gui-smoke.md)。
""",
    )
    write(
        "10_automation/cli-automation.md",
        """# CLI 自动化

## 基本约定

- 每个任务一个工作目录。
- 输入复制为固定名（如 `design.brd`），避免路径空格和原文件锁。
- stdout/stderr 分别捕获。
- 检查退出码、日志关键字、产物存在性和大小/哈希。
- 不把“文件存在”当作“内容正确”。

## 工具类型

| 类型 | 示例 | 是否需要 license | 输出 |
|---|---|---|---|
| 报告 | `report`、`dbstat` | 通常不签出 | 文本/CSV |
| 交换 | `extracta`、`ipc2581_out` | extracta 只要求存在产品许可但不签出 | XML/IPC |
| 制造 | `artwork`、`nctape` | 免签出 | Gerber/钻孔 |
| 数据模型 | `brd2dml` | 可能需要产品上下文 | DML |
| 数据库 | `dbdoctor`、`allegro_uprev` | 可无 GUI | 修复/升级副本 |

## 失败处理

`artwork` 和 `dbdoctor` 的样本都出现“非零退出码但产物可用”。因此结果对象必须同时包含 `exit_code`、`warnings`、`errors`、`artifacts` 和 `human_review_required`。

全量工具表见 [cli-tools.csv](../../catalog/cli-tools.csv)，实测摘要见 [CLI 矩阵](../evidence/cli-matrix.md)。
""",
    )
    write(
        "10_automation/skill-bridge.md",
        """# SKILL 与 TCP 桥

## 为什么需要桥

SKILL 本身没有通用 socket API。现有方案用 `ipcBeginProcess` 启动一个 Python helper，helper 持有 `127.0.0.1:9030`，外部程序发送表达式，helper 把结果写回。

## 已实测

| 请求 | 结果 |
|---|---|
| `"pong"` | 往返 16 ms |
| `axlVersionIdGet()` | 1795105308 |
| components | 56 |
| nets | 110 |
| DRC | 0 |
| 首器件 | `R5` |
| `axlDBCreateText` | 返回 dbid |
| `axlDeleteObject` | 返回 `t` |
| 语法错误 | 返回 ERROR，不导致 helper 崩溃 |

## 关键坑

- `ipcBeginProcess` 会把含空格的路径拆断；helper 必须放在无空格目录。
- SKILL list 用 `%L` 输出。
- 每个写操作要有唯一临时对象名并在 finally 中删除。
- TCP 请求要有超时；GUI 忙碌时 helper 不应无限等待。
- 同一设计不要并发写；读请求可以合并，写请求应串行。

## 建议的请求格式

```json
{
  "request_id": "uuid",
  "mode": "read|write|eval",
  "expr": "(length (axlDBGetDesign)->components)",
  "timeout_ms": 3000
}
```

响应至少包含 `ok`、`result`、`error`、`elapsed_ms`、`design`。
""",
    )
    write(
        "10_automation/mcp-contract.md",
        """# 未来 MCP 适配契约

本手册不实现 MCP 服务器，只定义后续适配层应遵守的接口。MCP 层不应直接暴露任意 shell 或任意 SKILL 字符串给不可信调用方；应把常用能力包装成有类型的工具。

## 能力发现

### `cadence.list_capabilities`

**输入**：`{}`  
**输出**：

```json
{
  "products": [{"id": "pcb-editor", "status": "installed|licensed|blocked"}],
  "routes": ["gui", "cli", "skill"],
  "catalog_version": "2026-11-24"
}
```

### `cadence.inspect_runtime`

**输入**：`{"application": "allegro.exe"}`  
**输出**：版本、窗口标题、产品选择状态、端口、当前设计、锁文件、许可错误。

## 设计与任务

### `cadence.open_design`

**输入**：`{"application": "allegro.exe", "path": "...", "read_only": true}`  
**输出**：`session_id`、`product`、`design`、`warnings`。

路径必须在允许的工作根内；默认只读；版本升级只对副本执行。

### `cadence.query_design`

**输入**：`{"session_id": "...", "query": "components|nets|drc|layers|summary"}`  
**输出**：结构化对象和 `evidence_id`。

### `cadence.execute_cli`

**输入**：`{"tool": "artwork.exe", "args": [...], "workdir": "...", "timeout_s": 120}`  
**输出**：`exit_code`、`stdout`、`stderr`、`artifacts[]`、`status`。

### `cadence.eval_skill`

**输入**：`{"session_id": "...", "expr": "...", "mode": "read|write"}`  
**输出**：`ok`、`result`、`error`、`elapsed_ms`。

### `cadence.send_ui_command`

**输入**：`{"session_id": "...", "command": "gloss", "wait": true}`  
**输出**：命令状态、活动命令、截图/控件状态。

### `cadence.cancel_task`

**输入**：`{"task_id": "..."}`  
**输出**：取消状态、已生成产物、日志路径。

## 错误码

| code | 含义 |
|---|---|
| `LICENSE_UNAVAILABLE` | 产品/feature 未签出 |
| `PRODUCT_DIALOG_PENDING` | 产品选择框未处理 |
| `DESIGN_LOCKED` | 设计锁或并发写冲突 |
| `INPUT_INVALID` | 文件/格式/参数不合法 |
| `UNSUPPORTED_VERSION` | 版本或格式不支持 |
| `TIMEOUT` | 超时，进程/窗口状态未知 |
| `ARTIFACT_MISSING` | 退出成功但未找到产物 |
| `REVIEW_REQUIRED` | 有 warning，需要人工签核 |

## 幂等与并发

- 读请求可并行；写请求按 session 串行。
- 每个任务有 `task_id`，产物落在唯一目录。
- 重试不能复用已被修改的输入副本。
- 取消后必须检查残留进程、锁文件和半成品。
""",
    )
    write(
        "10_automation/safety-concurrency.md",
        """# 安全、并发与证据

## 强制规则

1. 只操作副本；安装目录样本只读。
2. 不修改 license 文件、不绕过校验、不伪造 feature。
3. 不并发写同一 `.brd/.mcm/.sip`。
4. 写操作前记录锁文件/备份；结束后清理临时对象。
5. 不把产品选择框的出现当作登录成功。
6. 对非零退出码和 warning 做人工复核标记。

## 并发模型

| 资源 | 建议 |
|---|---|
| CLI 转换 | 每个任务独立工作目录，可并行 |
| Router 批处理 | 每个 DSN/输出目录独立 |
| PCB Editor/SKILL | 每设计一个会话，写请求串行 |
| 产品 token | 统计并发数，避免把 token(2) 当无限 |
| 端口 9030 | 单 helper/单会话，避免端口冲突 |

## 证据目录

```text
evidence/runs/<run-id>/
  input/          输入副本
  command.txt     命令/操作
  stdout.txt
  stderr.txt
  result.json     结构化结果
  artifacts/      产物
  screenshot/     截图（若可得）
```

## 结果判定

- `verified`：期望产物和关键状态都满足。
- `partial`：工具运行但只完成部分目标。
- `blocked`：许可/服务/输入/求解器阻断。
- `review`：产物存在但有 warning/内容待签核。
""",
    )
    write(
        "10_automation/cookbook.md",
        """# 调用配方

## 1. 打开 PCB 并读对象

```powershell
$env:CDS_LIC_FILE = "5280@localhost"
allegro.exe "D:\\work\\copy\\design.brd"
# GUI 中选择产品；然后在命令窗口：
skill load("D:/work/probe.il")
skill cdxProbe("D:/work/out.json")
```

## 2. 跑制造 CLI

```powershell
Copy-Item design.brd run\\design.brd
Set-Location run
"DEVICE_TYPE = GERBER_RS274X`nOUTPUT_UNITS = INCH" | Set-Content art_param.txt
artwork.exe design.brd
nctape.exe design.brd
ipc2581_out.exe -l -b -d -n -p -k -O -I -S -o design.xml design.brd
```

## 3. Router

```powershell
specctra.exe design.dsn -do trace.do -quit -s monitor.sts
```

## 4. 只读 SQL/目录查询

```powershell
rg "axlDBGetDesign|axlDRC" catalog\\skill-functions.csv
Import-Csv catalog\\features.csv | Where-Object product -match "PCB"
```

## 5. 结果收口

把命令、退出码、stdout/stderr、产物列表和 warning 写入 `result.json`，再由上层决定是否重试。不要把截图作为唯一证据。
""",
    )
    write(
        "10_automation/gui-smoke.md",
        """# GUI 冒烟记录（2026-11-24）

## 环境

- 安装：`D:\\software\\Cadence\\SPB_25.1`
- GUI 版本：25.1-2025-P001
- `CDS_LIC_FILE=5280@localhost`
- 端口 5280：未监听

## 已观察窗口

| 应用 | 窗口/标题 | 结果 |
|---|---|---|
| Capture | `25.1 Capture CIS Product Choices` | 13 项；选择后主窗口曾无响应，记录为 UI 风险 |
| Allegro PCB Editor | `Cadence 25.1 ALLEGRO Product Choices` | 5 项；选择 Enterprise 后进入 Start Page |
| OrCAD X | `Cadence Product Choices` | 3 项：Standard/Professional/Professional Plus |
| Aurora | `25.1 Sigrity Aurora Product Choices` | 2 项；选择后报 `No product licenses found` |
| APD | `Cadence 25.1 ALLEGRO Product Choices` | 4 项；选择后报无许可 |
| SystemSI/TopWb | `Cadence Topology Workbench Product Choices` | 12 项 |
| SystemPI | 同上 | 4 项 + SystemPI 选项 |
| SystemTI | 同上 | 2 项：Celsius Studio Advanced/Advanced V8 |
| Model Editor | `25.1 PSpice Model Editor Product Choices` | 5 项；无许可后 licensing error |
| Padstack Editor | `Padstack Editor` | 启动成功，默认 Thru Pin/Mils/1 位 |
| DB Doctor | `25.1 Physical Design Database Health Monitor` | 启动成功，含 Check/Output/DRC 选项 |
| Free Viewer | `(Read only) Allegro Free Physical Viewer` | 启动成功，只读 |
| Library Creator | `Connection Error` + `Allegro ECAD-MCAD Library Creator` | 客户端启动，库连接失败 |
| Model Integrity | `Model Integrity` | 启动成功，含 Validation/Project Workspace |
| PCB3D | 无稳定窗口 | 需要设计/模型上下文 |
| 3DVU | `3DVU.exe - 系统错误` | 直接启动失败 |

## 结论

“产品选择框可枚举”与“实际设计会话可用”必须分开记录。当前许可服务停止时，Aurora/APD 的 blocked 状态是真实状态，不应被历史成功覆盖。
""",
    )


def build_evidence() -> None:
    ev = ROOT / "evidence"
    ev.mkdir(exist_ok=True)
    sample_csv = ev / "runs" / "cli-sample-summary.csv"
    help_csv = ev / "runs" / "cli-help" / "summary.csv"
    sample = list(csv.DictReader(sample_csv.open(encoding="utf-8-sig"))) if sample_csv.exists() else []
    helps = list(csv.DictReader(help_csv.open(encoding="utf-8-sig"))) if help_csv.exists() else []

    rows = []
    for r in sample:
        rows.append(
            {
                "case_id": "CLI-" + r["case"].upper(),
                "area": "manufacturing/exchange",
                "route": "CLI",
                "procedure": r["tool"] + " (sample copy)",
                "expected": r.get("expected", ""),
                "observed": r.get("found", ""),
                "status": r["status"],
                "seconds": r.get("seconds", ""),
                "evidence": r["workdir"],
                "notes": f"exit={r.get('exit_code','')}",
            }
        )
    for r in helps:
        if r["status"] in ("documentation-only", "gui-skip"):
            continue
        rows.append(
            {
                "case_id": "HELP-" + r["tool"].replace(".", "_").upper(),
                "area": "cli-help",
                "route": "CLI",
                "procedure": r["tool"] + " -h",
                "expected": "help or error text",
                "observed": f"stdout={r['stdout_bytes']} stderr={r['stderr_bytes']}",
                "status": "verified" if r["status"] == "help-captured" else "partial",
                "seconds": r.get("seconds", ""),
                "evidence": "evidence/runs/cli-help/" + r["tool"].replace(".", "_"),
                "notes": r["status"],
            }
        )
    gui_rows = [
        ("GUI-CAPTURE-PRODUCT", "Capture", "product chooser + workspace", "13 product entries", "verified/partial", "main window unresponsive on one attempt"),
        ("GUI-PCB-PRODUCT", "PCB Editor", "product chooser", "5 entries; Enterprise selected", "verified", "Start Page opened"),
        ("GUI-ORCADX-PRODUCT", "OrCAD X", "product chooser", "3 entries", "verified", ""),
        ("GUI-AURORA-PRODUCT", "Aurora", "product chooser", "2 entries", "verified", "actual session blocked: no product licenses found"),
        ("GUI-APD-PRODUCT", "APD", "product chooser", "4 entries", "verified", "actual session blocked: no product licenses found"),
        ("GUI-SYSTEMSI-PRODUCT", "SystemSI/TopWb", "product chooser", "12 entries", "verified", ""),
        ("GUI-SYSTEMPI-PRODUCT", "SystemPI", "product chooser", "4 entries", "verified", ""),
        ("GUI-SYSTEMTI-PRODUCT", "SystemTI", "product chooser", "2 entries", "verified", ""),
        ("GUI-MODELED-PRODUCT", "Model Editor", "product chooser", "5 entries", "verified", "licensing error without license"),
        ("GUI-PADSTACK", "Padstack Editor", "startup", "MainWindow", "verified", "Thru Pin, Mils, 1 decimal"),
        ("GUI-DBDOCTOR", "DB Doctor", "startup", "health monitor", "verified", ""),
        ("GUI-FREEVIEWER", "Free Viewer", "startup", "read-only window", "verified", ""),
        ("GUI-LIBCREATOR", "Library Creator", "startup", "Connection Error + workspace", "partial", "library service not connected"),
        ("GUI-MODELINTEGRITY", "Model Integrity", "startup", "workspace", "verified", ""),
        ("GUI-PCB3D", "PCB3D", "startup", "no stable window", "blocked", "requires design/model context"),
        ("GUI-3DVU", "3DVU", "startup", "system error dialog", "blocked", ""),
    ]
    for cid, app, proc, obs, status, notes in gui_rows:
        rows.append(
            {
                "case_id": cid,
                "area": app,
                "route": "GUI",
                "procedure": proc,
                "expected": "window/dialog enumerable",
                "observed": obs,
                "status": status,
                "seconds": "",
                "evidence": "evidence/gui-smoke.md",
                "notes": notes,
            }
        )

    with (ev / "results.csv").open("w", encoding="utf-8-sig", newline="") as fh:
        fields = ["case_id", "area", "route", "procedure", "expected", "observed", "status", "seconds", "evidence", "notes"]
        w = csv.DictWriter(fh, fieldnames=fields)
        w.writeheader()
        w.writerows(rows)

    sample_table = md_table(
        [[r["case"], r["tool"], r["status"], r["exit_code"], r["found"], r["workdir"]] for r in sample],
        ["用例", "工具", "状态", "exit", "产物", "工作目录"],
    )
    help_counts: dict[str, int] = {}
    for r in helps:
        help_counts[r["status"]] = help_counts.get(r["status"], 0) + 1
    counts_table = md_table([[k, v] for k, v in sorted(help_counts.items())], ["help 状态", "数量"])
    (ev / "cli-matrix.md").write_text(
        f"""# CLI 实测矩阵

## 样本运行

{sample_table}

## 全量帮助探针

{counts_table}

说明：`-h` 不是所有 Cadence CLI 的通用帮助参数，部分工具会等待输入或直接打开 GUI，因此 `timeout` 不等于工具不可用。实际样本运行以 `cli-sample-summary.csv` 为准。

完整帮助记录位于 `evidence/runs/cli-help/`。
""",
        encoding="utf-8",
    )
    (ev / "test-plan.md").write_text(
        """# 实测计划与状态口径

## 优先级

1. 安装、版本、产品组、可执行文件、随装样本。
2. GUI 产品选择与主窗口。
3. 样本设计上的代表性功能。
4. `batchhelp` 全量 CLI 帮助。
5. 制造/交换/报告在副本上的真实运行。
6. SKILL/桥接读写。
7. Sigrity/热/复杂封装等耗时流程。

## 时间与降级

- 单个应用冒烟超过约 20 分钟：停止，保留窗口/错误，标 `partial`。
- 单条流程超过约 45 分钟：停止，保留 setup 和日志，标 `partial`。
- 缺许可/模型/服务/求解器：标 `blocked`，不编造结果。

## 状态

`verified`、`partial`、`blocked`、`review`、`indexed`。`indexed` 只表示目录已收录。

## 重要原则

所有设计修改使用副本；安装目录样本只读。退出码、日志、产物和 warning 分开记录。
""",
        encoding="utf-8",
    )
    (ev / "README.md").write_text(
        """# 证据目录

| 位置 | 内容 |
|---|---|
| `results.csv` | 统一实测矩阵 |
| `cli-matrix.md` | CLI 帮助与样本运行摘要 |
| `gui-smoke.md` | GUI 冒烟/产品选择/许可错误 |
| `runs/cli-*` | 本次 CLI 样本运行 |
| `runs/cli-help` | 全量 `-h` 探针 |
| `screenshots/` | 历史 GUI 截图 |
| `sources/` | 官网与本机来源记录 |
| `legacy/2026-11-19/` | 旧版报告、脚本、截图与原始实验 |

## 读证据的顺序

先读 `results.csv` 的状态，再打开对应 run 的 stdout/stderr/产物。不要只看截图或只看退出码。
""",
        encoding="utf-8",
    )
    (ev / "gui-smoke.md").write_text(
        """# GUI 冒烟记录（2026-11-24）

## 环境

- 安装：`D:\\software\\Cadence\\SPB_25.1`
- GUI 版本：25.1-2025-P001
- `CDS_LIC_FILE=5280@localhost`
- 端口 5280：未监听

## 观察

| 应用 | 窗口/标题 | 结果 |
|---|---|---|
| Capture | `25.1 Capture CIS Product Choices` | 13 项；主窗口曾无响应 |
| PCB Editor | `Cadence 25.1 ALLEGRO Product Choices` | 5 项；Enterprise 后进入 Start Page |
| OrCAD X | `Cadence Product Choices` | 3 项 |
| Aurora | `25.1 Sigrity Aurora Product Choices` | 2 项；选择后无许可错误 |
| APD | `Cadence 25.1 ALLEGRO Product Choices` | 4 项；选择后无许可错误 |
| SystemSI/TopWb | `Cadence Topology Workbench Product Choices` | 12 项 |
| SystemPI | 同上 | 4 项 |
| SystemTI | 同上 | 2 项 |
| Model Editor | `25.1 PSpice Model Editor Product Choices` | 5 项；licensing error |
| Padstack Editor | `Padstack Editor` | 启动成功 |
| DB Doctor | `25.1 Physical Design Database Health Monitor` | 启动成功 |
| Free Viewer | `(Read only) Allegro Free Physical Viewer` | 启动成功 |
| Library Creator | `Connection Error` + 工作区 | 库连接失败 |
| Model Integrity | `Model Integrity` | 启动成功 |
| PCB3D | 无稳定窗口 | 需要设计/模型上下文 |
| 3DVU | `3DVU.exe - 系统错误` | 直接启动失败 |

## 错误原文

`ERROR(SPMHSY-50): No product licenses found, exiting. If you used -product option, or selected a product license to use as default, use 'allegro -product help' for list of available products.`

Aurora 与 APD 的同一条错误分别指向 `allegro` 与 `apd` 的产品帮助，说明启动器最终仍走共享 Allegro 许可体系。
""",
        encoding="utf-8",
    )


def build_extra_pages() -> None:
    write(
        "06_sigrity/automation.md",
        """# Sigrity 自动化边界

## 已知

- `aurora.exe`、`SystemSI/PI/TI.exe` 是启动器壳，不是独立命令行求解器。
- Aurora 产品框可枚举，但当前无许可。
- 历史 Aurora 主界面可枚举 13 个工作流。
- 未发现公开的 Aurora CLI 入口。

## 可行方向

1. 在 GUI 中完成 Design Setup，再用工作流面板执行。
2. 通过底层 Sigrity 脚本/自动化接口（若有）执行，需另行验证版本支持。
3. 用 `brd2dml` 准备输入，但不要假设 DML 包含全部 setup。

## 结果对象

至少记录设计版本、叠层/材料、网络/端口、模型、激励、求解器、日志、结果文件和收敛状态。没有这些，阻抗/眼图/IR Drop 数值不可比较。
""",
    )
    write(
        "07_library-and-data/model-tools.md",
        """# 模型工具

## Model Editor

启动时出现 `25.1 PSpice Model Editor Product Choices`，条目包括 PSpice A/D、OrCAD X PSpice Designer、Allegro PSpice System Designer、PSpice Designer Plus、OrCAD X Professional Plus。当前无许可时进入 `PSpice Utility licensing error`。

## Model Integrity

启动成功，包含 Project Workspace、Validation Window、Output Window、File/Edit/Tools 菜单。它用于检查 IBIS/模型语法、接口和兼容性；检查通过不代表通道仿真通过。

## 建议流程

1. 用 Model Integrity 做语法/接口检查。
2. 用 Model Editor 修正/生成模型。
3. 在 PSpice/SystemSI 中绑定模型。
4. 记录模型版本、pin map、corner 和温度。
""",
    )
    write(
        "08_manufacturing-exchange/cli-matrix.md",
        """# CLI 全量矩阵

完整机器可读目录：

- [cli-tools.csv](../../catalog/cli-tools.csv)：70 个 batchhelp 主题。
- [commands.csv](../../catalog/commands.csv)：2094 条编辑器命令。
- [applications.csv](../../catalog/applications.csv)：397 个可执行组件。

本轮帮助探针摘要见 [evidence/cli-matrix.md](../../evidence/cli-matrix.md)，原始 stdout/stderr 在 `evidence/runs/cli-help/`。

## 状态说明

`-h` 对部分工具不是帮助参数，会出现 timeout；这不等于工具不可用。真实样本运行以 `evidence/runs/cli-sample-summary.csv` 为准。
""",
    )
    write(
        "09_collaboration-3d/edm-pulse.md",
        """# EDM 与 Pulse

## 组成

安装目录含 `EDMFlowManagerJRE.exe`、`pulsepreview.exe`、`pulsevcs64.dll`、`PulseServerDAO64.dll`、`pulselibimport.bat`、`pulsereportgen.bat` 等。

## 依赖

EDM/Pulse 不是单机编辑器：它依赖工程库、服务端、账号和数据库。没有服务连接时，客户端可能没有可交互窗口或只显示连接错误。

## 自动化

先验证服务端/账号/工程库，再调用项目、版本、流程和 BOM 接口。不要把 Pulse 的协作数据与 Allegro `.brd` 的本地副本混为一谈。
""",
    )
    write(
        "09_collaboration-3d/pcb3d.md",
        """# PCB 3D 与 3D Viewer

## 输入

板框、器件高度、3D 模型、层叠厚度和坐标系。

## 输出

3D 视图、装配检查、STEP/3D 交换和机械干涉结果。

## 本机

- PCB Editor 内有 `3D Canvas`/`3DX Canvas` 按钮。
- `pcb3d.exe` 直接启动没有稳定窗口，说明需要设计/模型上下文。
- `3DVU.exe` 直接启动出现系统错误。

结论：3D 能力不能在“无输入直接启动”下验收；需要带板和模型重测。
""",
    )
    write(
        "09_collaboration-3d/design-migration.md",
        """# 设计迁移

`DesignMigration.exe` 位于 `tools/pcbdw/cae_tools/DesignMigration/windows`。本次直接启动未形成稳定窗口，说明它需要源设计/迁移配置或依赖 GUI 上下文。

迁移流程至少要做：

1. 备份源设计。
2. 建立层、封装、网络和器件映射。
3. 导入并生成迁移报告。
4. 重建约束/叠层/库。
5. 重新 DRC 和制造输出。

迁移后不能直接假设“看起来一样”就等价；约束、差分对、等长和铜皮常常需要人工重建。
""",
    )


def main() -> None:
    build_overview_pages()
    build_capture_pages()
    build_pcb_pages()
    build_automation_pages()
    build_product_pages()
    build_extra_pages()
    build_evidence()
    print("manual generated")


if __name__ == "__main__":
    main()
