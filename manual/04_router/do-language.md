# SPECCTRA `.do` 脚本

## 最小骨架

```text
unit mil
rule pcb (clearance 7 (type wire_wire))
rule pcb (width 7)
grid smart (via 1)(wire 1)
fanout 5
route 25
clean 2
route 50 16
clean 4
write routes final.rte
report status final.sts
```

## 语义

- `fanout` 先为高密度器件生成 escape。
- `route` 参数控制迭代/轮数；冲突不一定单调，但趋势应下降。
- `clean` 减少过孔、整理拓扑，也可能产生失败。
- `write routes` 是回灌输入；`report status` 是证据。
- `bestsave` 只在结果变好时写检查点，不能把文件写入次数当作 pass 数。

## 注意

`.do` 参数强依赖设计规则和产品档位。先用小样本、短轮数验证命令语法，再扩到大板。
