# 静态二进制分析

工具：`pe_scan.py`（纯 Python，只读）

```powershell
python pe_scan.py <exe> <out.json>
```

## allegro.exe

| 指标 | 值 |
|---|---|
| 文件大小 | 230,536,016 字节 |
| PE 节数 | 8 |
| `.text` | 190,261,265 字节 |
| 导入函数 | 9,698 |
| 可打印字符串 | 416,812 |
| 去重后 `axl*` 符号 | 976 |

命中的 `axl*` 示例：`axlOpenDesign`、`axlFilmCreate`、`axlGetXSection`、`axlDBDeleteProp`、
`axlLayerCreateNonConductor`、`axlPinData`、`axlTextOrientation`。

命中的 feature 字符串：`SIP4150` `SIP4160` `PA3100` `PA3110` `PA3810` `PA3850`
`PA5631` `PA5700` `PA5750` `PA5800` `PA5900`。

## apd.exe / aurora.exe

| 指标 | 值 |
|---|---|
| 大小 | 308 KB / 597 KB |
| 导入 | 43 |
| 字符串 | 176 / 178 |

结论：两者是启动器，只负责选产品并拉起 `allegro.exe`；功能差异由 license 与产品名决定，不在二进制里。

## 边界

不做反汇编、不做符号恢复、不碰 license 校验。目标是「哪些能力被编进来了」的清单化。
