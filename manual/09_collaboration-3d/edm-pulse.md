# EDM 与 Pulse

## 组成

安装目录含 `EDMFlowManagerJRE.exe`、`pulsepreview.exe`、`pulsevcs64.dll`、`PulseServerDAO64.dll`、`pulselibimport.bat`、`pulsereportgen.bat` 等。

## 依赖

EDM/Pulse 不是单机编辑器：它依赖工程库、服务端、账号和数据库。没有服务连接时，客户端可能没有可交互窗口或只显示连接错误。

## 自动化

先验证服务端/账号/工程库，再调用项目、版本、流程和 BOM 接口。不要把 Pulse 的协作数据与 Allegro `.brd` 的本地副本混为一谈。
