# 导入、导出与 ECO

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
