# Autopilot 实测证据

## 本次实现的关键结果

| 验证 | 结果 |
|---|---|
| `dotnet build CadenceAuto.slnx` | 成功，0 errors |
| `dotnet test CadenceAuto.slnx --no-build` | 10/10 通过 |
| C++ CadenceAgent | VS 2026 BuildTools Release 构建成功 |
| OrCAD X 主窗口 | 截图 1,407,080 bytes；UIA 112 个元素 |
| MaaFramework | `DirectHit → DoNothing` 执行成功 |
| 多文件 PCB 流水线 | 2 个 .brd 连续完成，生成全部制造/交换产物 |
| Router lesson1 | 256U 产品，完成率 100%，未连接 0，过孔 123 |

## 目录

- `orcad-main.png`：CadenceAgent 截取的 OrCAD X 主窗口。
- `orcad-uia.json`：CadenceAgent 导出的 UIA 元素。
- `capture-test.png`：早期窗口截图测试。
- `router-lesson1/`：完整 `.do/.did/.sts/.rte/.wir/router-result.json` 与运行事件。

实际流水线运行证据位于 `../testdata/runs/`、`../testdata/ui-runs*/` 和 `../testdata/maa-runs*/`。每个运行目录包含 `run.json`、`events.jsonl`、`state.json` 和产物文件。
