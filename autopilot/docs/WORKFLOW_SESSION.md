# Workflow 会话与隐藏 UID

## 打开 Workflow

```powershell
cadence-auto workflow open board-flow
```

提示符会固定在当前 workflow：

```text
workflow(board-flow)>
```

会话中的命令不需要重复写 workflow：

```text
view
view warnings
location set OUTPUT '${RUN_DIR}/router'
step modify autoroute --bind OUTPUT=ROUTED_OUTPUT
attach router-autoroute --step autoroute
exec --continue-on-error
ignore-warning F001
close
# or: deactivate
```

支持的命令：

| 命令 | 作用 |
|---|---|
| `view [warnings]` | 查看 workflow、解析路径和校验问题 |
| `location ...` | 管理位置变量 |
| `step ...` | 管理步骤和 Plugin 端口绑定 |
| `attach <router>` | 插入 `cadence.router` 步骤 |
| `exec ...` | 执行当前 workflow |
| `router ...` | Router 管理 |
| `plugin ...` | Plugin 发现 |
| `file ...` | 输入文件管理 |
| `rename ...` | 修改当前 workflow 的 ID 或名称 |
| `close` / `deactivate` | 退出 workflow 会话 |

退出后，当前 workflow 仍保存在 CLI 状态中，普通模式下的 `exec` 和 `workflow view` 也可以省略
workflow 参数。

## 隐藏 UID

Workflow 和 Router 都有自己的稳定隐藏 UID：

```json
"uid": "f120e96349144eeca4e7c8634ac65f69"
```

Workflow 引用 Router 时同时保存可读配置 ID 和稳定 UID：

```json
{
  "config": "router-autoroute",
  "configUid": "aa97b985d9fc45d49c49d3ea9f10ac20"
}
```

执行和校验优先使用 `configUid`。因此修改 Router 的可读 ID 或名称不会断开引用。

## 重命名

只修改显示名称：

```powershell
cadence-auto router rename my-route --name "High Density Router"
cadence-auto workflow rename board-flow --name "High Density Board Flow"
```

同时修改可读 ID 和名称：

```powershell
cadence-auto router rename my-route hd-router --name "High Density Router"
cadence-auto workflow rename board-flow hd-board-flow --name "High Density Board Flow"
```

重命名会移动可读目录，但隐藏 UID 不变：

```text
routers/my-route/       -> routers/hd-router/
workflows/board-flow/   -> workflows/hd-board-flow/
```

CLI 当前选中的 workflow 使用 UID 跟踪，因此即使在 workflow 会话内重命名，后续 `exec` 仍会指向
同一个 workflow。

旧 workflow/router 缺少 UID 时，会在第一次读写时自动生成并保存。
