# Sigrity 工作流与求解边界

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
