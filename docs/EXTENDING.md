# 扩展指南

## 工作区插件

将插件目录放到 `<workspace>/packs/<id>/`。`pack.json` 的 `id` 与目录名一致，`schemaVersion` 为 `1.0`。应用档案、定位器和 capability 放在插件的 `apps/` 和 `capabilities/` 中，沿用工作区的清单格式。加载器会校验版本、引用及应用、定位器、capability、命令和 suite 名称冲突。使用 `ac capability lint` 检查安装情况。

PCB 验证包在 `recipes/` 中定义桌面操作、输入和结果映射，并在 `pack.json` 的 `suites` 中列出批次定义文件。Capability 清单的 `recipe` 路径相对插件根目录。定位器与配方文件可直接更新，下次启动时加载。已有操作包括等候窗口、点击菜单和控件、填写字段、读取结果及等待文件。参考[PCB 验证包](../packs/pcb-verification/pack.json)和 [DRC 配方](../packs/pcb-verification/recipes/drc.json)。

## 1. 新增一个 capability

1. **命名**：动宾结构，`<app>.<domain>.<action>`，例如 `allegro.export.gerber`。
2. **建目录**：`capabilities/<id>/capability.json`。
3. **定参数/输出**：类型、必填、默认值、文件扩展名。
4. **定前置**：`requires` 表达式（可引用参数与 session）。
5. **定 driver 链**：优先控制台/批处理，再 UIA，再视觉；写清 `priority`。
6. **写 `with`**：工具名、参数模板、工作目录、期望文件。
7. **定后置**：`verify`，例如 `file_exists(outputs.report)`。
8. **定证据**：`evidence` 声明（trace/截图/产物）。
9. **加 CLI（可选）**：无状态能力写 `cli.command`（2–3 段路径）、`aliases`、`summary`、`standalone: true` 和 `positional`；会直接出现在 `<app> <command>` 下，不需要改 CLI 代码。有状态能力写 `standalone: false` 以占用命令名。
10. **加 mock**：至少包含 `{ "id": "mock", "kind": "mock", "priority": 100 }`；需要特定输出值时写 `mock` 字段。
11. **验证**：

```bash
ac capability view my.capability
ac capability lint
ac capability commands
ac capability health
ac workflow plan <id> --input ... --explain-drivers
ac run start <workflow> --input ... --mock
ac myapp myaction --mock
```

## 2. 新增一个软件

1. 建 `apps/<app>/app.json`：进程、版本、executables、窗口签名、产品对话框、通道、语言。
2. 建 `apps/<app>/locators/*.json`：UIA/菜单/OCR 定位器，带 `lastVerified` 与 confidence。
3. 写 capability pack：先覆盖 open/snapshot/close 和一条核心业务动作。
4. 选择/新增 driver；优先复用桌面、CLI、console。
5. 如果动作是多步编排（例如 Router），实现 `AppRuntime`：

```cpp
class MyRuntime final : public AppRuntime {
    std::string app() const override { return "myapp"; }
    bool handles(const std::string& id) const override { return id == "myapp.action"; }
    DriverResult execute(const Capability&, const AppProfile*, const DriverRequest&,
                         DriverRegistry&, SessionManager&) override;
};
```

注册到 `make_default_runtimes()`。

6. 用 mock 跑通 workflow；再在真机跑 golden run。
7. 更新 `docs/CAPABILITIES.md` 的内置目录。

## 3. 新增一个 driver

实现 `IDriver`：

```cpp
class MyDriver final : public IDriver {
public:
    std::string id() const override { return "mydriver"; }
    DriverKind kind() const override { return DriverKind::Console; }
    DriverProbe probe(const AppProfile* app) override;      // 只读
    DriverResult execute(const DriverRequest& request) override;
    Json health(const AppProfile* app) override;
};
```

注册到 `make_default_drivers()`。要求：

- `probe` 不做副作用，只检查进程/窗口/文件/端口/agent。
- `execute` 填充 `outputs`、`sessionId`、`state`、`attempts`，失败填充 `Error{category,code,message,driver,locator}`。
- 所有失败都要有 typed error；不要只打印日志。
- 证据写入 `artifacts/`，或通过 `outputs` 暴露路径（CallExecutor 自动登记存在文件）。

## 4. Windows 代理协议

`ac-agent.exe` 是独立的 Win32/UIA 辅助进程，命令行形式：

```text
ac-agent.exe <command> [--key value ...]
```

- 成功时 stdout 输出 JSON（或纯文本，客户端会包装为 `{"text": ...}`），退出码 0。
- 失败时 stderr 输出原因，非 0 退出码。
- 常用命令：

| 命令 | 参数 | 说明 |
|---|---|---|
| `probe` | — | 返回 agent/桌面可用性 |
| `launch` | `--exe --args --cwd --wait-title --product-dialog --product-strategy --timeout-ms` | 启动、选择产品、等待窗口；返回 `{handle,pid,title}` |
| `list-windows` | `--filter` | 枚举可见窗口 |
| `find-window` | `--title --process --wait-ms` | 等待/查找窗口 |
| `capture` | `--hwnd --out --source` | 截图（PrintWindow 或屏幕） |
| `close-window` | `--hwnd` | 关闭窗口 |
| `click-menu` | `--hwnd --path File/Export/Gerber` | 逐级点击菜单 |
| `uia-dump` | `--hwnd --type --max` | 导出 UIA 树 |
| `uia-click` | `--hwnd --name --id --type --path --index --mode` | 定位并点击/Invoke |
| `uia-set-text` | `--hwnd --name --id --text` | 设置文本 |
| `select-product` | `--title --item --highest --mode --wait-ms --pid --hwnd` | 等待并选择产品对话框中的列表项 |
| `type` | `--hwnd --text` | Unicode 文本输入 |
| `press-key` | `--hwnd --key --modifier` | 虚拟键 |
| `children` | `--hwnd` | 子窗口枚举 |

Agent 路径发现顺序：`AC_AGENT` → `CADENCE_AGENT_PATH` → 当前目录/bins 下的 `ac-agent.exe`。

## 5. Windows 情况矩阵

接新软件/新 driver 时至少检查：

- [ ] 非交互会话（服务/计划任务）快速失败
- [ ] 管理员/标准用户权限一致
- [ ] DPI 100/125/150/200%
- [ ] 单屏/双屏/负坐标
- [ ] 中英文 UI
- [ ] 输入法输入
- [ ] RDP 断连/锁屏
- [ ] 多实例/多窗口
- [ ] 无许可/低档位许可
- [ ] 长路径/网络路径
- [ ] 高对比度/暗色主题
- [ ] Win10/Win11

## 6. 测试建议

- **单元**：parser、formatter、表达式、validator、planner。
- **契约**：每个 capability + mock driver，覆盖成功、失败、回退。
- **集成**：`ac run start <workflow> --mock`。
- **Golden**：真机 VM，保留 `plan/events/ui-trace/run`。
- **兼容**：Windows 矩阵、中英文、DPI。

## 7. 不要做的事

- 不要在 workflow 里写 hwnd、坐标、控件名、exe 路径。
- 不要在 Engine 里加 `switch (app)`；软件差异放 manifest/app/runtime。
- 不要让 CLI 直接实现业务规则；调用 Application 服务。
- 不要把注释当作执行语义；注释只进 `note`。
- 不要新增图灵完备语法；复杂逻辑用受控 capability。
