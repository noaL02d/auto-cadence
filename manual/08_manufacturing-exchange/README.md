# 制造与数据交换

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
