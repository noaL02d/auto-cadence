# 约束管理

## 规则族

| 族 | 典型项 | 影响 |
|---|---|---|
| Spacing | line-line、line-shape、via-pin | 几何间距 |
| Physical | 线宽、neck width、via list | 可制造性与阻抗 |
| Electrical | stub、via count、total etch length | 高速拓扑 |
| Differential | primary gap、uncoupled length、neck gap | 差分完整性 |
| Region/Class | 区域覆盖、网络类 | 规则优先级 |

## 输入输出

输入是网络/器件/区域和规则值；输出是 Constraint Manager 数据库、DRC 依据和 `techfile` 导出内容。

## 注意

- 约束的优先级和区域覆盖容易相互矛盾。
- 从 `techfile` 导入规则前要先做差异审查。
- 只改 DRC 显示而没更新规则，会让报告和真实设计脱节。
- 高速规则应与叠层、参考平面和回流路径一起验证。
