# CLI 实测矩阵

## 样本运行

| 用例 | 工具 | 状态 | exit | 产物 | 工作目录 |
|---|---|---|---|---|---|
| dbstat | dbstat.exe | verified | 0 |  | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-dbstat |
| report-sum | report.exe | verified | 0 | summary.txt | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-report-sum |
| report-drc | report.exe | verified | 0 | drc.txt | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-report-drc |
| report-bom | report.exe | verified | 0 | bom.txt | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-report-bom |
| report-net | report.exe | verified | 0 | net.txt | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-report-net |
| report-xsec | report.exe | verified | 0 | xsection.txt | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-report-xsec |
| report-eln | report.exe | verified | 0 | length.txt | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-report-eln |
| report-ucn | report.exe | verified | 0 | unconnected.txt | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-report-ucn |
| extracta | extracta.exe | verified | 0 | design.xml | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-extracta |
| ipc2581 | ipc2581_out.exe | verified | 0 | design_ipc2581.xml | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-ipc2581 |
| ipc356 | ipc356_out.exe | verified | 0 | design.ipc | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-ipc356 |
| artwork | artwork.exe | verified | 1 | photoplot.log | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-artwork |
| nctape | nctape.exe | verified | 0 | design-1-4.drl | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-nctape |
| pdf | pdf_out.exe | verified | 0 | design.pdf | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-pdf |
| idx | idx_out.exe | verified | 0 | design.idx | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-idx |
| techfile | techfile.exe | verified | 0 | design.tcfx | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-techfile |
| brd2dml | brd2dml.exe | verified | 0 | design.dml | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-brd2dml |
| dbdoctor-check | dbdoctor.exe | verified | 1 |  | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-dbdoctor-check |
| uprev | allegro_uprev.exe | verified | 1 | design_up.brd | D:\work_space\Research\Junchi Yan\cadence\evidence\runs\cli-uprev |

## 全量帮助探针

| help 状态 | 数量 |
|---|---|
| documentation-only | 12 |
| gui-skip | 5 |
| help-captured | 40 |
| help-empty | 3 |
| timeout | 10 |

说明：`-h` 不是所有 Cadence CLI 的通用帮助参数，部分工具会等待输入或直接打开 GUI，因此 `timeout` 不等于工具不可用。实际样本运行以 `cli-sample-summary.csv` 为准。

完整帮助记录位于 `evidence/runs/cli-help/`。
