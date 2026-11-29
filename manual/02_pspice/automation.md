# PSpice 自动化

## 可行路线

1. **网表/批处理**：用 `.cir` 或导出的网表交给 PSpice 命令入口，固定分析卡和输出。
2. **Capture 工程脚本**：批量改属性、生成网表、启动仿真。
3. **波形后处理**：解析 `.out`/波形数据，计算测量指标。
4. **模型检查**：先用 Model Integrity/Model Editor，再进入通道仿真。

## 不建议的路线

- 依赖 GUI 的当前选中波形作为唯一结果来源。
- 在没有记录模型版本和随机种子的情况下比较蒙特卡洛结果。
- 把 PSpice 的 `.dsn` 当作 SPECCTRA 设计输入。

## 最小回归包

```text
input/
  design.opj
  design.dsn
  models/
run/
  design.cir
  design.out
  measurements.csv
  stdout.txt
  stderr.txt
  result.json
```

当前复核没有可签出的 PSpice 许可，实际求解状态为 blocked；历史样本和产品帮助仍可用于建立脚本骨架。
