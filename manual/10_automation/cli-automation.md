# CLI 自动化

## 基本约定

- 每个任务一个工作目录。
- 输入复制为固定名（如 `design.brd`），避免路径空格和原文件锁。
- stdout/stderr 分别捕获。
- 检查退出码、日志关键字、产物存在性和大小/哈希。
- 不把“文件存在”当作“内容正确”。

## 工具类型

| 类型 | 示例 | 是否需要 license | 输出 |
|---|---|---|---|
| 报告 | `report`、`dbstat` | 通常不签出 | 文本/CSV |
| 交换 | `extracta`、`ipc2581_out` | extracta 只要求存在产品许可但不签出 | XML/IPC |
| 制造 | `artwork`、`nctape` | 免签出 | Gerber/钻孔 |
| 数据模型 | `brd2dml` | 可能需要产品上下文 | DML |
| 数据库 | `dbdoctor`、`allegro_uprev` | 可无 GUI | 修复/升级副本 |

## 失败处理

`artwork` 和 `dbdoctor` 的样本都出现“非零退出码但产物可用”。因此结果对象必须同时包含 `exit_code`、`warnings`、`errors`、`artifacts` 和 `human_review_required`。

全量工具表见 [cli-tools.csv](../../catalog/cli-tools.csv)，实测摘要见 [CLI 矩阵](../../evidence/cli-matrix.md)。
