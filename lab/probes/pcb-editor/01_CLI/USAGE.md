# 命令行

## 实测

```powershell
allegro.exe -nograph -s probe_min.scr cds_routed_25.1.brd
# stdout: No licenses available, exiting program.
# exit : 2
```

同机 GUI 实例可正常使用，说明限制在「无界面会话签不出 license」，而非软件损坏。

## 参数速查（`share\pcb\batchhelp\allegro.txt`）

| 参数 | 作用 |
|---|---|
| `-s/-S <script>` | 启动时回放 .scr，可多个、按序，最多 63 个 |
| `-p <dir>` | 指定起始目录 |
| `-product <name>` / `-option <name>` | 指定产品与选项，`-product help` 列可用值 |
| `-nograph` | 伪无界面 |
| `-readonly` | 禁止保存 |
| `-safe` | 不加载用户/站点配置 |
| `-sq` / `-orcad` | 分别过滤 SI 授权 / OrCAD 授权 |

## 建议

1. 先做 license 预检：`Test-NetConnection localhost -Port 5280`。
2. 预检不过就走 GUI + SKILL，不要浪费时间去调 `-b`。
3. `-product help` 在无界面模式下会挂起，需在 GUI 里试。
