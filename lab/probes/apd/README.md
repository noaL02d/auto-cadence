# APD（Advanced Package Designer）

| 项 | 值 |
|---|---|
| 可执行文件 | `D:\software\Cadence\SPB_25.1\tools\bin\apd.exe` |
| 产品选择 | 4 项（Advanced Package Designer / APD Layout / APD Professional / APD Expert） |
| 样本 | `..\_shared\samples\FullAdder\apd\fulladd_placed_swp.mcm` |

## 实测

- 启动弹「Cadence 25.1 ALLEGRO 产品选择」，选 APD Layout 后进入 `Allegro X APD Layout`。
- 打开 `fulladd_placed_swp.mcm` 需接受 17.2 → 25.1 格式升级。
- SKILL 探针读到：`components_n = 4`、`nets_n = 18`、`drc_count = 0`。
- UI 器件表：U1 ORGATE / U2 ANDGATE / U3 NOTGATE / U4 ANDGATE，footprint `DIP14_3`，层 `Surface`。
- 应用模式包含：布局编辑、蚀刻编辑、引线键合编辑、Symbol 编辑；工具栏有 Wirebond、DFA 约束、裸片层叠。

## 坑

**只拷 .mcm 会打开空画布**。样本引用了原工程路径（日志里出现 `Cannot change to directory c:/desktop/pp`），
必须整目录拷贝 `FullAdder\` 再打开。`fulladd.mcm` 本身是未布局版本，画布同样为空；要看内容请用 `fulladd_placed_swp.mcm`。

## 产品选项与能力差异

见 [../../../evidence/legacy/2026-11-19/LICENSE_NOTES.md](../../../evidence/legacy/2026-11-19/LICENSE_NOTES.md)。APD 系的 feature 是 `SIP4150`（APD）、`SIP4160`（SiP Layout Bundle）。
