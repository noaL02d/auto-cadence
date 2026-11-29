# License 观察记录

## 环境

| 项 | 值 |
|---|---|
| `CDS_LIC_FILE` | `5280@localhost`（用户级） |
| 5280 端口 | 测试时无进程监听 |
| GUI 会话 | 正常，可打开 25.1 设计 |
| 无界面批处理 | `No licenses available, exiting program.` exit 2 |

结论：本机 license 只在 GUI 会话路径上可用；凡是要跑 `-nograph -b` 的场景都先做一次预检。

## 启动器产品选项（实测）

### APD（`apd.exe`）

弹窗标题「Cadence 25.1 ALLEGRO 产品选择」，4 个选项：

1. Allegro X Advanced Package Designer
2. Allegro X APD Layout
3. Allegro X APD Professional
4. Allegro X APD Expert

`share\pcb\batchhelp\apd.txt` 给出的产品码与选项：

| 产品码 | 名称 |
|---|---|
| SIP4150 | Allegro X Advanced Package Designer |
| SIP4160 | Allegro X SiP Layout Bundle |
| SIP226 | SiP Layout Option |
| SIP230 | Silicon Layout Option |
| SIP231 | APD RF Layout Option |
| SIP4170 | Integrity 3D-IC Option |
| PA5920 | Sigrity Aurora IC Package Analysis |

### Sigrity Aurora（`aurora.exe`）

弹窗标题「25.1 Sigrity Aurora 产品选择」，2 个选项：

1. Sigrity Aurora PCB Analysis
2. Sigrity Aurora PCB Analysis Token (2)

括号里的 `(2)` 是可签出的 token 数量，不是版本号。

## 二进制里能看到的 feature 字符串

对 `allegro.exe` 做字符串扫描（416812 条可打印串）后命中的 feature 形态：

`SIP4150` `SIP4160` `PA3100` `PA3110` `PA3810` `PA3850` `PA5631` `PA5700` `PA5750` `PA5800` `PA5900`

用途：判断某个产品能力是否编进了这份二进制（不代表你有该授权）。

## 边界

- 本文只记录**观察到的**签出行为与产品名，不修改任何 license 文件。
- 未使用任何激活/补丁工具，也未分析 license 校验逻辑。
- 若要恢复无界面批处理，正确方向是让 license 服务在 5280 上常驻可用，或改用 GUI + SKILL 链路。
