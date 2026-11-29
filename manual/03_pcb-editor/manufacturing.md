# 制造输出

## 输出清单

| 产物 | 工具 | 前置 | 验证 |
|---|---|---|---|
| Gerber `.art` | artwork | `art_param.txt`、film/层配置 | 层数、单位、孔径、负片 |
| Excellon `.drl` | nctape | 钻孔/精度 | 孔数、刀具表、文件名 |
| IPC-2581 `.xml` | ipc2581_out | BOM/网络/叠层选项 | XML 可解析、内容开关 |
| IPC-356 `.ipc` | ipc356_out | 网络/测试信息 | 文件非空、网络可读 |
| PDF | pdf_out | 层/装配配置 | 位号、板框、比例 |
| IDX | idx_out | 板框/器件 | 机械坐标 |

## 本机样本结果

- `artwork` 生成 TOP/GND/VCC/BOTTOM 四层，均带 warning；原因是 DRC 过期、缺少 Photoplot Outline。
- `nctape` 生成 534 孔，输出名 `design-1-4.drl`，说明设计名的小数点会影响命名。
- `ipc2581_out` 生成 XML；`brd2dml` 生成 DML。

## 不要做的事

不要修改安装样本后直接导出；不要在 DRC 过期时把 Gerber 当作已签核交付；不要把空文件当作成功。
