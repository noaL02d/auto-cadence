# 模型工具

## Model Editor

启动时出现 `25.1 PSpice Model Editor Product Choices`，条目包括 PSpice A/D、OrCAD X PSpice Designer、Allegro PSpice System Designer、PSpice Designer Plus、OrCAD X Professional Plus。当前无许可时进入 `PSpice Utility licensing error`。

## Model Integrity

启动成功，包含 Project Workspace、Validation Window、Output Window、File/Edit/Tools 菜单。它用于检查 IBIS/模型语法、接口和兼容性；检查通过不代表通道仿真通过。

## 建议流程

1. 用 Model Integrity 做语法/接口检查。
2. 用 Model Editor 修正/生成模型。
3. 在 PSpice/SystemSI 中绑定模型。
4. 记录模型版本、pin map、corner 和温度。
