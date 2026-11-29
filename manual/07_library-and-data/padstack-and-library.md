# Padstack 与库

## Padstack Editor

本机启动成功，默认 `Thru Pin`、单位 `Mils`、1 位小数。它定义焊盘、钻孔、阻焊、钢网、过孔栈等。

输入：层、形状、尺寸、钻孔/镀覆、阻焊/钢网规则。输出：`.pad` 和设计中的 padstack 引用。

注意：修改焊盘后，已有设计需要 refresh padstack；层映射错误会在 Gerber/钻孔暴露。

## Library Creator

本机出现 `Connection Error`，同时存在 `Allegro ECAD-MCAD Library Creator` 工作区窗口。说明客户端能启动，但库服务/连接未完成。

自动化必须先验证库服务器、账号和路径，再操作库对象；不能把“窗口出现”当作库可用。
