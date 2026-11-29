# SPB 25.1 图集

由 `build_diagrams.py` 生成，坐标与锚点全部固定，保证同层等高、连线正交、能直线就不拐弯。

| 图 | 内容 | 文件 |
|---|---|---|
| 总览 | 五条产品线 + 共享平台层 | `spb25-overview.drawio` / `.png` / `.svg` |
| PCB Editor | 数据模型 → 功能模块 → 输出 | `spb25-pcb-editor.drawio` |
| 封装 / SiP | Die → 基板 → 键合 → BGA → 板级 | `spb25-package-sip.drawio` |
| Router | Setup → Fanout → … → Post-process | `spb25-router.drawio` |
| Sigrity | 模型提取 → 拓扑 → 仿真 → 优化 → 报告 | `spb25-sigrity.drawio` |

## 版式

- 24px 网格；模块 180×64 / 230×80；行距 40，列距 56。
- 连线 `orthogonalEdgeStyle`，入口/出口锚定对侧面；需要拐弯时最多 2 个弯。
- 每张图先跑结构校验，再目视检查重叠、裁切、穿节点。

## 重新生成

```powershell
python .\build_diagrams.py

$dir = $PWD
foreach ($f in 'spb25-overview','spb25-pcb-editor','spb25-package-sip','spb25-router','spb25-sigrity') {
    python "C:\Users\bikuh\.codex\skills\drawio-skill\scripts\validate.py" "$dir\$f.drawio" --score
    & 'D:\software\draw.io\draw.io.exe' -x -f png --width 2200 -o "$dir\$f.png" "$dir\$f.drawio"
    & 'D:\software\draw.io\draw.io.exe' -x -f png -e -s 2 -o "$dir\$f.drawio.png" "$dir\$f.drawio"
    python "C:\Users\bikuh\.codex\skills\drawio-skill\scripts\repair_png.py" "$dir\$f.drawio.png"
    & 'D:\software\draw.io\draw.io.exe' -x -f svg -e --embed-svg-images -o "$dir\$f.svg" "$dir\$f.drawio"
}
```

最近一次校验：5 张图全部 `0 error / 0 warning`，`score 0`（0 穿节点、0 交叉、0 重叠）。
