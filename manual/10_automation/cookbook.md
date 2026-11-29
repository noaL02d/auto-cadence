# 调用配方

## 1. 打开 PCB 并读对象

```powershell
$env:CDS_LIC_FILE = "5280@localhost"
allegro.exe "D:\work\copy\design.brd"
# GUI 中选择产品；然后在命令窗口：
skill load("D:/work/probe.il")
skill cdxProbe("D:/work/out.json")
```

## 2. 跑制造 CLI

```powershell
Copy-Item design.brd run\design.brd
Set-Location run
"DEVICE_TYPE = GERBER_RS274X`nOUTPUT_UNITS = INCH" | Set-Content art_param.txt
artwork.exe design.brd
nctape.exe design.brd
ipc2581_out.exe -l -b -d -n -p -k -O -I -S -o design.xml design.brd
```

## 3. Router

```powershell
specctra.exe design.dsn -do trace.do -quit -s monitor.sts
```

## 4. 只读 SQL/目录查询

```powershell
rg "axlDBGetDesign|axlDRC" catalog\skill-functions.csv
Import-Csv catalog\features.csv | Where-Object product -match "PCB"
```

## 5. 结果收口

把命令、退出码、stdout/stderr、产物列表和 warning 写入 `result.json`，再由上层决定是否重试。不要把截图作为唯一证据。
