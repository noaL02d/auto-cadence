# DRC、测试点与 DFM

## DRC

输入：设计几何、层、约束和豁免。输出：DRC 标记、计数、报告。`axlDRCUpdate()` 可更新；批量 CLI `report -v drc` 可生成文本报告。

本机 `report -v sum` 明确显示 `DRC State: OUT OF DATE`，同时 `DRC Errors: 0`；这说明 DRC 计数为零并不等于规则已重新计算。

## 测试点

测试点会占用布线通道，并影响夹具/测试覆盖率。自动化应先确认网络、测试点规则和可访问面，再添加。

## DFM

DFM 检查制造能力：最小线宽/间距、阻焊、钻孔、板边、丝印等。DFM 通过不等于电气 SI/PI 通过。
