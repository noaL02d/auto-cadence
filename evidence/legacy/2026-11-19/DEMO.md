# 5 分钟演示手册

原则：只拍**证据**，不拍无关界面。4 张图 + 1 页报告就能讲完。

## 演示前 30 秒

```powershell
cd "D:\work_space\Research\Junchi Yan\cadence"
start .\REPORT.html
```

## 四张必拍截图

| # | 拍什么 | 文件 | 讲什么 |
|---|---|---|---|
| 1 | 启动器的产品选择框 | `_shared\out\01_apd_product_choices.png` | 「同一个 exe 能扮演不同授权等级的产品」 |
| 2 | APD 打开封装 | `_shared\out\03_apd_layout_fulladd.png` | 「4 个门电路、引线键合、Surface/Base 层」 |
| 3 | PCB Editor 打开板 | `_shared\out\06_pcb_editor_board.png` | 「59 器件 110 网络的真实板子」 |
| 4 | 制造产物目录 | `pcb-editor\04_Manufacturing\out\` | 「Gerber 四层 + 钻孔 + IPC-2581」 |

补充素材：`_shared\out\04_aurora_products.png`（Aurora 两个 token）、`_shared\out\05_aurora_main.png`（13 个分析工作流）。

## 四页讲法

**第 1 页 · 问题**
Cadence 是黑盒商业 EDA，能不能程序化调用？三条路线：SKILL 脚本、命令行批处理、文件级导出。

**第 2 页 · 链路**
```
Python / 人工
  → allegro.exe（GUI 会话，唯一能签出 license 的形态）
  → SKILL cdxProbe()
  → txt 报告
  → ipc2581_out / artwork / nctape（免签出）
  → Gerber / IPC-2581 / Excellon
```

**第 3 页 · 结果表**
直接贴 `REPORT.html` 的用例表，9 个 verified、1 个 partial、2 个 blocked，颜色一眼分清。

**第 4 页 · 结论与边界**
能做什么：读对象、跑 SKILL、导制造数据、批量转换。
不能做什么：无人值守跑 `-nograph -b`（license 限制）；Aurora 无公开批处理入口。
下一步：把 SKILL 探针扩成写操作（建板/放件/布线），需要先在 GUI 会话里验证事务与回滚。

## 展示产物本身（可选 30 秒）

```powershell
Get-ChildItem "pcb-editor\04_Manufacturing\out" | Select Name,Length
Get-Content "pcb-editor\04_Manufacturing\out\TOP.art" -TotalCount 6
```

第一行就能看到 `File Format: Gerber RS274X` 与 `File Origin: Cadence Allegro 25.1-P001`——比口头说明有说服力。

## 注意

- 对外材料不要出现 license 服务器地址、补丁文件、激活工具字样。
- 截图用 `Win + Shift + S` 或本包的 `_shared\scripts\capture_window.ps1`。
- `out\` 里的文字报告比截图更抗质疑，优先展示报告。
