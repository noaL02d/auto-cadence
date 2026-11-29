# IPC、PDF、IDX、STEP 与 DML

| 产物 | 工具 | 输入 | 输出 | 注意 |
|---|---|---|---|---|
| IPC-2581 | `ipc2581_out` | `.brd` + `-l -b -d -n -p -k -O -I -S` | XML | 选项决定内容完整度 |
| IPC-356 | `ipc356_out` | `.brd` | `.ipc` | 裸板测试 |
| PDF | `pdf_out` | `.brd` + `-o -r` | PDF | 检查位号/板框 |
| IDX | `idx_out` | `.brd` + `-o` | `.idx` | 机械/热交换 |
| STEP | `step_out` | 设计 + 3D 配置 | STEP | 单位/模型完整性 |
| DML | `brd2dml` | `.brd` | `.dml` | Sigrity 输入，非完整设计 |

样本重跑均已生成对应文件；具体命令和证据见 [制造总览](README.md)。
