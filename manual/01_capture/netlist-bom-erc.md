# 网表、BOM、ERC 与交叉探测

## 顺序

1. 完成器件、连接、层次和封装映射。
2. 运行 ERC，处理悬空、驱动冲突和端口问题。
3. 生成目标工具网表（Allegro/PSpice/其他）。
4. 生成 BOM，检查 DNP、替代料和分组。
5. 与 PCB 建立交叉探测，核对器件/网络。

## 网表输出

Allegro 常见输出是 `pstxnet.dat`、`pstxprt.dat`、`pstchip.dat` 等。它们是 PCB 导入和 ECO 的输入，不是普通日志。器件封装名、参考位号和网络名必须与 PCB 端一致。

## ERC 与 DRC 的区别

ERC 检查原理图的电气意图；DRC 检查 PCB 的物理/电气规则。ERC 通过不代表 PCB 可制造，PCB DRC 通过也不代表原理图没有逻辑问题。

## 交叉探测

需要 Capture 与 PCB 的 design name/网表状态一致。自动化时应记录当前选中的器件/网络和两端窗口标题，避免在错误设计上高亮。

## 证据

本机样本工程位于 `lab/_shared/samples/FullAdder/`，包含 `.DSN`、`.opj`、`.OLB` 和 Allegro/APD 子目录，可作为课程式复现输入。
