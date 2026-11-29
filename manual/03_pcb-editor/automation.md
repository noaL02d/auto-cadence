# PCB Editor 自动化

## 已验证

- SKILL 只读探针：56 components / 110 nets / 0 DRC。
- TCP 桥：ping 16 ms、对象计数、首器件 R5、创建/删除文本成功。
- GUI：产品框 5 项，Enterprise 进入 Start Page。

## 未验证/受限

- `-nograph -b` 传统批处理曾因无许可失败。
- 当前许可端口未监听，无法打开设计重跑 DRC。
- 引脚交换、自动布局、等长、测试点等交互命令只做了菜单/命令级盘点。

## 路线选择

| 需求 | 路线 |
|---|---|
| 读对象/计数 | SKILL 探针或 TCP 桥 |
| 写少量对象 | SKILL + 事务/清理 |
| 制造输出 | CLI |
| 交互布线/DRC | GUI + 命令窗口 |
| 长期服务 | 常驻 GUI + TCP helper |
