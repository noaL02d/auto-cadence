# Gerber 与钻孔

## Artwork

输入 `.brd` + cwd 下 `art_param.txt` + film/层配置。最小参数：

```text
DEVICE_TYPE = GERBER_RS274X
OUTPUT_UNITS = INCH
```

样本生成 TOP/GND/VCC/BOTTOM 四层，日志有 DRC 过期、缺少 Photoplot Outline 等 warning。warning 不等于文件无效，但必须让设计负责人签核。

## nctape

输入 `.brd`，输出 Excellon `.drl` 和 `ncdrill.log`。样本 534 孔：13 mil 390、35 mil 80、36 mil 10、42 mil 50、96 mil NPTH 4。

注意：设计名的小数点会改变输出名；精度/单位/刀具表要与板厂确认。
