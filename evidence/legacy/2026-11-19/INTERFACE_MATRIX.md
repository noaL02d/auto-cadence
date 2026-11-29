# 接口路线矩阵

状态口径：`verified` 本机跑通；`partial` 部分可用；`blocked` 受阻且原因明确。

| 组件 | 路线 | 入口 | 状态 | 证据 |
|---|---|---|---|---|
| PCB Editor | GUI 启动 | `allegro.exe <board>` | verified | `_shared/out/06_pcb_editor_board.png` |
| PCB Editor | 无界面批处理 | `allegro.exe -nograph -b -s script` | blocked | `_shared/out/batch_nolicense.txt` |
| PCB Editor | SKILL | `skill load(...)` + `axl*` | verified | `pcb-editor/02_SKILL/out/skill_probe_cds_routed.txt` |
| PCB Editor | 制造导出 | `artwork / nctape / ipc2581_out` | verified | `pcb-editor/04_Manufacturing/out/` |
| PCB Editor | 格式转换 | `extracta -X` | verified | `pcb-editor/03_File_Format/out/cds_routed_25.1.xml` |
| PCB Editor | 实例间发命令 | `allegro_sendcmd.exe` | partial | 进程可运行，命令未进入目标会话 |
| PCB Editor | 常驻桥接 | `ipcBeginProcess` + TCP 127.0.0.1:9030 | verified | `pcb-editor/02_SKILL/bridge/out/bridge_demo.json` |
| PCB Editor | 二进制 | PE 结构 + 字符串族 | verified | `pcb-editor/05_Binary_RE/out/allegro_pe.json` |
| APD | 启动器产品选择 | 启动时弹出产品列表 | verified | `_shared/out/01_apd_product_choices.png` |
| APD | SKILL | 同一份 `cdx_probe.il` | verified | `apd/02_SKILL/out/skill_probe_fulladd_swp.txt` |
| APD | 无界面批处理 | `apd.exe -nograph -s` | blocked | 壳程序 0.4 s 即 exit 0，不执行脚本；`allegro.exe -product "Allegro X Advanced Package Designer" -nograph` 则 exit 2 且无输出（见 `_shared/out/apd_batch*.out`） |
| APD | 二进制 | 启动器壳，43 导入 | verified | `apd/05_Binary_RE/out/apd_pe.json` |
| Sigrity Aurora | 启动器产品选择 | 2 个产品 + Token(2) | verified | `_shared/out/04_aurora_products.png` |
| Sigrity Aurora | 分析工作流 | 13 个内置 workflow | partial | `_shared/out/05_aurora_main.png` |
| Sigrity Aurora | 命令行批处理 | 未发现公开入口 | blocked | — |

## 关键接口事实

**SKILL 输出格式**：`axlVersionIdGet` 等函数返回的是 list 而非 string，`fprintf` 必须用 `%L`。用 `%s` 会报
`argument #2 should be a string` 并中断整个脚本——这是第一次探针失败的真实原因。

**批处理语法**（来自 `share\pcb\batchhelp\allegro.txt`）：
`-s/-S <script>` 最多 63 个脚本按序回放；`-nograph` 只是伪无界面；`-readonly` 禁存；
`-product <name>` 与 `-option <name>` 可显式指定产品与选项，`-product help` 列出可用值。

**免签出 CLI**：`extracta` 的帮助原文写明「only requires that a PCB product license exists, but does not check out any licenses」，
与实测一致——这四个转换工具在批处理被拒时仍能工作。

**Gerber 前置条件**：`artwork.exe` 需要 cwd 下有 `art_param.txt`；最小可用内容只有两行：

```text
DEVICE_TYPE = GERBER_RS274X
OUTPUT_UNITS = INCH
```

**钻孔命名坑**：设计名带小数点（`cds_routed_25.1.brd`）时，`nctape` 输出文件名会变成 `cds_routed_25-1-4.1`。
