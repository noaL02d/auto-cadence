# 安全、并发与证据

## 强制规则

1. 只操作副本；安装目录样本只读。
2. 不修改 license 文件、不绕过校验、不伪造 feature。
3. 不并发写同一 `.brd/.mcm/.sip`。
4. 写操作前记录锁文件/备份；结束后清理临时对象。
5. 不把产品选择框的出现当作登录成功。
6. 对非零退出码和 warning 做人工复核标记。

## 并发模型

| 资源 | 建议 |
|---|---|
| CLI 转换 | 每个任务独立工作目录，可并行 |
| Router 批处理 | 每个 DSN/输出目录独立 |
| PCB Editor/SKILL | 每设计一个会话，写请求串行 |
| 产品 token | 统计并发数，避免把 token(2) 当无限 |
| 端口 9030 | 单 helper/单会话，避免端口冲突 |

## 证据目录

```text
evidence/runs/<run-id>/
  input/          输入副本
  command.txt     命令/操作
  stdout.txt
  stderr.txt
  result.json     结构化结果
  artifacts/      产物
  screenshot/     截图（若可得）
```

## 结果判定

- `verified`：期望产物和关键状态都满足。
- `partial`：工具运行但只完成部分目标。
- `blocked`：许可/服务/输入/求解器阻断。
- `review`：产物存在但有 warning/内容待签核。
