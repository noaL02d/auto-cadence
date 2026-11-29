#!/usr/bin/env python3
"""Generate the SPB 25.1 draw.io diagram set with fixed, hand-planned geometry."""

from __future__ import annotations

import os
import xml.sax.saxutils as sx

OUT = os.path.dirname(os.path.abspath(__file__))

PALETTE = {
    "front":    ("#dae8fc", "#6c8ebf"),
    "sim":      ("#fff2cc", "#d6b656"),
    "impl":     ("#d5e8d4", "#82b366"),
    "pkg":      ("#e1d5e7", "#9673a6"),
    "analysis": ("#ffe6cc", "#d79b00"),
    "mfg":      ("#f5f5f5", "#666666"),
    "shared":   ("#f5f5f5", "#666666"),
    "accent":   ("#f8cecc", "#b85450"),
}

EDGE_BASE = (
    "edgeStyle=orthogonalEdgeStyle;rounded=0;orthogonalLoop=1;jettySize=auto;"
    "html=1;endArrow=block;endSize=8;strokeWidth=1.5;fontSize=11;"
)


def esc_label(text: str) -> str:
    return sx.escape(text).replace("\n", "&#xa;")


class Doc:
    def __init__(self, name: str, width: int, height: int):
        self.name = name
        self.width = width
        self.height = height
        self.cells: list[str] = []
        self._id = 2

    def new_id(self) -> str:
        i = str(self._id)
        self._id += 1
        return i

    def container(self, label, x, y, w, h, fill="#f5f5f5", stroke="#666666", start=30):
        cid = self.new_id()
        style = (
            f"swimlane;startSize={start};html=1;whiteSpace=wrap;"
            f"fillColor={fill};strokeColor={stroke};fontStyle=1;fontSize=14;"
            "verticalAlign=top;align=left;spacingLeft=12;"
        )
        self.cells.append(
            f'<mxCell id="{cid}" value="{esc_label(label)}" style="{style}" vertex="1" parent="1">'
            f'<mxGeometry x="{x}" y="{y}" width="{w}" height="{h}" as="geometry" /></mxCell>'
        )
        return cid, x, y

    def node(self, label, x, y, w, h, role="impl", parent=None, bold=False, dashed=False):
        nid = self.new_id()
        fill, stroke = PALETTE[role]
        style = (
            f"rounded=1;arcSize=12;whiteSpace=wrap;html=1;fillColor={fill};strokeColor={stroke};"
            "fontSize=12;"
        )
        if bold:
            style += "fontStyle=1;"
        if dashed:
            style += "dashed=1;"
        px, py = (0, 0)
        par = "1"
        if parent:
            par, px, py = parent
            x, y = x - px, y - py
        self.cells.append(
            f'<mxCell id="{nid}" value="{esc_label(label)}" style="{style}" vertex="1" parent="{par}">'
            f'<mxGeometry x="{x}" y="{y}" width="{w}" height="{h}" as="geometry" /></mxCell>'
        )
        return nid

    def edge(self, src, dst, side_out, side_in, label="", dashed=False, points=None, color="#666666"):
        eid = self.new_id()
        frac = {"r": (1, 0.5), "l": (0, 0.5), "t": (0.5, 0), "b": (0.5, 1)}
        ex, ey = frac[side_out]
        nx, ny = frac[side_in]
        style = (
            EDGE_BASE
            + f"strokeColor={color};"
            + f"exitX={ex};exitY={ey};exitDx=0;exitDy=0;"
            + f"entryX={nx};entryY={ny};entryDx=0;entryDy=0;"
        )
        if dashed:
            style += "dashed=1;"
        geom = '<mxGeometry relative="1" as="geometry"'
        if points:
            arr = "".join(f'<mxPoint x="{px}" y="{py}" />' for px, py in points)
            geom += f'><Array as="points">{arr}</Array></mxGeometry>'
        else:
            geom += " />"
        val = esc_label(label)
        self.cells.append(
            f'<mxCell id="{eid}" value="{val}" style="{style}" edge="1" parent="1" '
            f'source="{src}" target="{dst}">{geom}</mxCell>'
        )
        return eid

    def text(self, label, x, y, w=400, h=24, size=12, bold=False, color="#333333"):
        tid = self.new_id()
        style = f"text;html=1;align=left;verticalAlign=middle;fontSize={size};fontColor={color};"
        if bold:
            style += "fontStyle=1;"
        self.cells.append(
            f'<mxCell id="{tid}" value="{esc_label(label)}" style="{style}" vertex="1" parent="1">'
            f'<mxGeometry x="{x}" y="{y}" width="{w}" height="{h}" as="geometry" /></mxCell>'
        )
        return tid

    def save(self):
        body = "\n        ".join(self.cells)
        xml = f'''<?xml version="1.0" encoding="UTF-8"?>
<mxfile host="drawio" version="26.0.0">
  <diagram name="{sx.escape(self.name)}">
    <mxGraphModel page="1" pageWidth="{self.width}" pageHeight="{self.height}" grid="1" gridSize="10" guides="1" tooltips="1" connect="1" arrows="1" fold="1" math="0" shadow="0">
      <root>
        <mxCell id="0" />
        <mxCell id="1" parent="0" />
        {body}
      </root>
    </mxGraphModel>
  </diagram>
</mxfile>
'''
        path = os.path.join(OUT, f"{self.name}.drawio")
        with open(path, "w", encoding="utf-8") as f:
            f.write(xml)
        print("wrote", path)


# ---------------------------------------------------------------- overview
def overview():
    d = Doc("spb25-overview", 1720, 860)
    d.text("Cadence SPB 25.1 — 五条产品线共享一套数据与约束平台", 40, 10, 1200, 30, 18, True)

    cols = [
        ("前端 / 仿真", 40, "front", ["OrCAD Capture", "Capture CIS", "OrCAD X", "PSpice AD", "PSpice AA"]),
        ("PCB 实现", 360, "impl", ["Allegro PCB Editor", "OrCAD X Presto", "Allegro Router", "Library Creator", "DB Doctor"]),
        ("封装 / SiP", 680, "pkg", ["APD", "SiP Layout", "RFSiP", "Integrity 3D-IC", "Substrate 叠层"]),
        ("信号 / 电源", 1000, "analysis", ["Sigrity Aurora", "SystemSI", "SystemPI", "SystemTI", "Topology Workbench"]),
        ("制造 / 交换", 1320, "mfg", ["Gerber (artwork)", "Excellon (nctape)", "IPC-2581", "IPC-356", "PDF / IDX"]),
    ]
    bottoms = []
    for title, x, role, items in cols:
        cid, cx, cy = d.container(title, x, 60, 280, 460, *PALETTE[role])
        last = None
        for i, label in enumerate(items):
            if not label:
                continue
            last = d.node(label, x + 20, 110 + i * 72, 240, 54, role, parent=(cid, cx, cy), bold=True)
        bottoms.append(last)

    sc, sx0, sy0 = d.container("共享平台层", 40, 600, 1560, 180, *PALETTE["shared"])
    shared = [
        ("统一数据库\n.brd / .mcm / .sip", 45),
        ("Constraint Manager\n间距 / 物理 / 电气", 365),
        ("SKILL / axl*\n800+ 个函数", 685),
        ("交换格式\nIPC-2581 / ODB++ / DSN", 1005),
        ("FlexNet 授权\nfeature / product / token", 1325),
    ]
    chips = []
    for label, x in shared:
        chips.append(d.node(label, x, 650, 270, 100, "shared", parent=(sc, sx0, sy0), bold=True))

    for src, dst in zip(bottoms, chips):
        d.edge(src, dst, "b", "t", dashed=True, color="#666666")
    return d


# ---------------------------------------------------------------- PCB editor
def pcb_editor():
    d = Doc("spb25-pcb-editor", 1420, 720)
    d.text("Allegro X PCB Editor — 数据模型 → 功能模块 → 输出", 40, 10, 1100, 30, 18, True)

    dc, dx, dy = d.container("数据模型", 40, 60, 1320, 130, *PALETTE["shared"])
    models = ["Design (.brd)", "Net / Pin / DRC", "Cline / Via", "Shape / Keepout", "Constraint"]
    for i, m in enumerate(models):
        d.node(m, 70 + i * 252, 110, 220, 56, "front", parent=(dc, dx, dy), bold=True)

    mc, mx, my = d.container("功能模块", 40, 240, 1320, 250, *PALETTE["impl"])
    modules = [
        ("布局 / 自动布局", 70, 290), ("交互布线 / 推挤", 400, 290),
        ("自动布线接口", 730, 290), ("约束管理", 1060, 290),
        ("铜皮 / 挖空", 70, 380), ("平滑 / 等长", 400, 380),
        ("测试点 / DFM", 730, 380), ("SKILL / 批处理", 1060, 380),
    ]
    for label, x, y in modules:
        d.node(label, x, y, 290, 64, "impl", parent=(mc, mx, my), bold=True)

    oc, ox, oy = d.container("输出", 40, 540, 1320, 130, *PALETTE["mfg"])
    outs = ["BRD 数据库", "Gerber / 钻孔", "IPC-2581 / IPC-356", "报告 / PDF / IDX"]
    for i, o in enumerate(outs):
        d.node(o, 70 + i * 320, 590, 290, 56, "mfg", parent=(oc, ox, oy), bold=True)

    d.edge(dc, mc, "b", "t", color="#666666")
    d.edge(mc, oc, "b", "t", color="#666666")
    return d


# ---------------------------------------------------------------- package / SiP
def package_sip():
    d = Doc("spb25-package-sip", 1500, 560)
    d.text("APD / SiP — 从裸片到封装基板再到板级", 40, 10, 1100, 30, 18, True)

    stages = ["Die / 硅片", "封装基板", "键合 / 凸点", "BGA / 引脚", "板级 / 系统"]
    xs = [40, 330, 620, 910, 1200]
    ids = []
    for x, s in zip(xs, stages):
        ids.append(d.node(s, x, 90, 230, 80, "pkg", bold=True))
    for a, b in zip(ids, ids[1:]):
        d.edge(a, b, "r", "l")

    tools = [("APD", 40), ("SiP Layout", 330), ("RFSiP", 620), ("Integrity 3D-IC", 910)]
    for label, x in tools:
        tid = d.node(label, x, 270, 230, 62, "impl", bold=True)
        d.edge(tid, ids[xs.index(x)], "t", "b", dashed=True)

    out = d.node("输出：.mcm / .sip\n基板制造数据", 1200, 430, 230, 64, "mfg", bold=True)
    d.edge(ids[4], out, "b", "t", color="#666666")
    return d


# ---------------------------------------------------------------- router
def router():
    d = Doc("spb25-router", 1760, 450)
    d.text("Allegro PCB Router — 一次 autoroute 的阶段顺序", 40, 10, 1200, 30, 18, True)

    stages = ["Setup", "Fanout", "Global Guide", "Layer Assign", "Detail Route", "Push / Shove", "Clean", "Post-process"]
    xs = [40 + i * 210 for i in range(8)]
    ids = []
    for x, s in zip(xs, stages):
        ids.append(d.node(s, x, 90, 180, 70, "impl", bold=True))
    for a, b in zip(ids, ids[1:]):
        d.edge(a, b, "r", "l")

    d.edge(ids[6], ids[4], "b", "b", label="rip-up / 协商迭代", dashed=True,
           points=[(xs[6] + 90, 230), (xs[4] + 90, 230)], color="#b85450")

    out = d.node("产物：.rte / .ses + Pass Report", 1200, 330, 800, 60, "mfg", bold=True)
    d.edge(ids[7], out, "b", "t", color="#666666")
    d.text("Pass 指标：over-congestion · cross · unconnects · vias", 40, 410, 1200, 24, 12, False)
    return d


# ---------------------------------------------------------------- Sigrity
def sigrity():
    d = Doc("spb25-sigrity", 2080, 360)
    d.text("Sigrity — 从模型提取到仿真报告", 40, 10, 1100, 30, 18, True)

    stages = ["模型提取", "拓扑 / 网络", "仿真", "优化", "报告"]
    tags = ["brd2dml / DML\nIBIS / S 参数", "Topology Workbench\nSystemSI 拓扑", "Aurora · SystemSI\nSystemPI · SystemTI", "参数扫描 / 优化\nPowerDC / OptimizePI", "眼图 / 阻抗 / 热\nPDF / CSV"]
    xs = [320 + i * 290 for i in range(5)]
    ids = []
    for x, s in zip(xs, stages):
        ids.append(d.node(s, x, 80, 250, 70, "analysis", bold=True))
    for a, b in zip(ids, ids[1:]):
        d.edge(a, b, "r", "l")

    for x, t in zip(xs, tags):
        d.node(t, x, 190, 250, 80, "shared", dashed=True)

    inp = d.node("输入：.brd / .dml\nIBIS-AMI / 叠层", 40, 80, 230, 70, "front", bold=True)
    outp = d.node("输出：S 参数 / 眼图\nPDN 阻抗 / 温度", 1780, 80, 230, 70, "mfg", bold=True)
    d.edge(inp, ids[0], "r", "l", color="#666666")
    d.edge(ids[4], outp, "r", "l", color="#666666")
    return d


def main():
    for fn in (overview, pcb_editor, package_sip, router, sigrity):
        fn().save()


if __name__ == "__main__":
    main()
