# 制造输出

四条命令都在本目录下执行（cwd 决定日志与输出位置）。

## 1. IPC-2581

```powershell
ipc2581_out.exe -l -b -d -o cds_routed_full.xml ..\..\..\_shared\samples\cds_routed_25.1.brd
```

- `-l` 层信息、`-b` BOM、`-d` 钻孔信息
- 输出 24,472 字节，`IPC2581 version: IPC2581-B`
- 不带参数时只有 2,996 字节

## 2. Gerber

先在本目录放 `art_param.txt`：

```text
DEVICE_TYPE = GERBER_RS274X
OUTPUT_UNITS = INCH
```

```powershell
artwork.exe ..\..\..\_shared\samples\cds_routed_25.1.brd
```

产出 `TOP.art / GND.art / VCC.art / BOTTOM.art`。
警告两项：DRC 过期、缺 Photoplot Outline。exit code 为 1（有警告），文件仍有效。

## 3. 钻孔

```powershell
nctape.exe ..\..\..\_shared\samples\cds_routed_25.1.brd
```

产出 Excellon：13 mil × 390、35 mil × 80、36 mil × 10。
设计名含小数点时输出名会变成 `cds_routed_25-1-4.1`。

## 4. 逻辑视图

```powershell
extracta.exe -X ..\..\..\_shared\samples\cds_routed_25.1.brd
```

## 注意

这四条都**不签出 license**，在批处理被拒的环境里仍可用——这是本次最有价值的发现。
