# 库、焊盘与数据库维护

这一组工具把“设计数据库”变成可复用库和可检查资产。它们不是主流程的替代品，但决定了设计能否被正确打开、复用和制造。

| 工具 | 入口 | 作用 | 输入 | 输出 | 本机状态 |
|---|---|---|---|---|---|
| Library Creator | `tools/lcclient/bin/libcreator.exe` | 建库、符号/封装库管理 | 库服务器/本地库、器件数据 | 库对象、索引 | 启动出现 `Connection Error`，工作区窗口存在但库连接未完成 |
| Padstack Editor | `padstack_editor.exe` | 焊盘栈和过孔定义 | 几何、钻孔、层参数 | `.pad` | 启动成功，默认 `Thru Pin`、`Mils`、`1` 位小数 |
| DB Doctor | `dbdoctor.exe` / `dbdoctor_ui.exe` | 数据库体检、修复、升级 | `.brd/.mcm` 副本 | 检查日志、修复副本 | CLI 样本检查 1 warning/0 errors；GUI 启动成功 |
| Free Viewer | `allegro_free_viewer.exe` | 只读查看 | `.brd` | 只读视图 | 启动成功，标题明确 `(Read only)` |
| Model Editor | `ModelEd.exe` | 模型编辑 | IBIS 等模型 | 模型文件 | 出现 PSpice Utility 产品框；无许可时进入 licensing error |
| Model Integrity | `modelintegrity.exe` | 模型语法/接口检查 | IBIS 等模型 | 检查报告 | 启动成功，含 Project Workspace/Validation Window |

## 关键注意事项

- 库路径和库服务器权限优先于“功能是否存在”。Library Creator 的连接错误说明工具能启动但业务服务未必可用。
- Padstack 的层映射、钻孔、阻焊/钢网参数会直接影响制造输出；修改焊盘栈后要刷新设计中的引用。
- DB Doctor 只在副本上运行；`-drc` 与 `-check_only` 的副作用不同。
- Viewer 只能证明数据库可读，不能证明设计可编辑或约束完整。

## 相关页面

- [焊盘与库](padstack-and-library.md)
- [数据库体检](database-health.md)
- [模型工具](model-tools.md)
