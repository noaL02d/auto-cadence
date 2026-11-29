# SKILL 与 TCP 桥

## 为什么需要桥

SKILL 本身没有通用 socket API。现有方案用 `ipcBeginProcess` 启动一个 Python helper，helper 持有 `127.0.0.1:9030`，外部程序发送表达式，helper 把结果写回。

## 已实测

| 请求 | 结果 |
|---|---|
| `"pong"` | 往返 16 ms |
| `axlVersionIdGet()` | 1795105308 |
| components | 56 |
| nets | 110 |
| DRC | 0 |
| 首器件 | `R5` |
| `axlDBCreateText` | 返回 dbid |
| `axlDeleteObject` | 返回 `t` |
| 语法错误 | 返回 ERROR，不导致 helper 崩溃 |

## 关键坑

- `ipcBeginProcess` 会把含空格的路径拆断；helper 必须放在无空格目录。
- SKILL list 用 `%L` 输出。
- 每个写操作要有唯一临时对象名并在 finally 中删除。
- TCP 请求要有超时；GUI 忙碌时 helper 不应无限等待。
- 同一设计不要并发写；读请求可以合并，写请求应串行。

## 建议的请求格式

```json
{
  "request_id": "uuid",
  "mode": "read|write|eval",
  "expr": "(length (axlDBGetDesign)->components)",
  "timeout_ms": 3000
}
```

响应至少包含 `ok`、`result`、`error`、`elapsed_ms`、`design`。
