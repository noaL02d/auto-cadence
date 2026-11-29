"""Build the 6-slide summary deck from the measured results."""

from pathlib import Path

from pptx import Presentation
from pptx.dml.color import RGBColor
from pptx.enum.text import PP_ALIGN
from pptx.util import Emu, Inches, Pt

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "slides" / "Cadence_25.1_Tests.pptx"

BG = RGBColor(0x12, 0x15, 0x1A)
PANEL = RGBColor(0x1B, 0x20, 0x27)
TEXT = RGBColor(0xE6, 0xE6, 0xE6)
DIM = RGBColor(0x8B, 0x94, 0x9E)
ACCENT = RGBColor(0x4C, 0x9A, 0xFF)
GOOD = RGBColor(0x5F, 0xE0, 0x8A)
WARN = RGBColor(0xFF, 0xD1, 0x66)
BAD = RGBColor(0xFF, 0x7B, 0x72)

prs = Presentation()
prs.slide_width = Inches(13.333)
prs.slide_height = Inches(7.5)
BLANK = prs.slide_layouts[6]


def slide():
    s = prs.slides.add_slide(BLANK)
    s.background.fill.solid()
    s.background.fill.fore_color.rgb = BG
    return s


def text(s, x, y, w, h, content, size=18, color=TEXT, bold=False, align=PP_ALIGN.LEFT):
    box = s.shapes.add_textbox(Inches(x), Inches(y), Inches(w), Inches(h))
    tf = box.text_frame
    tf.word_wrap = True
    lines = content.split("\n")
    for i, line in enumerate(lines):
        p = tf.paragraphs[0] if i == 0 else tf.add_paragraph()
        p.alignment = align
        run = p.add_run()
        run.text = line
        run.font.size = Pt(size)
        run.font.color.rgb = color
        run.font.bold = bold
        run.font.name = "Microsoft YaHei"
    return box


def table(s, x, y, w, h, data, widths, size=12):
    rows, cols = len(data), len(data[0])
    shape = s.shapes.add_table(rows, cols, Inches(x), Inches(y), Inches(w), Inches(h))
    tbl = shape.table
    for i, cw in enumerate(widths):
        tbl.columns[i].width = Inches(cw)
    for r in range(rows):
        for c in range(cols):
            cell = tbl.cell(r, c)
            cell.text = str(data[r][c])
            cell.fill.solid()
            cell.fill.fore_color.rgb = PANEL if r else RGBColor(0x17, 0x1B, 0x21)
            p = cell.text_frame.paragraphs[0]
            p.font.size = Pt(size)
            p.font.name = "Microsoft YaHei"
            p.font.color.rgb = DIM if r == 0 else TEXT
            p.font.bold = r == 0
    return shape


def pill(s, x, y, label, color):
    shape = s.shapes.add_shape(1, Inches(x), Inches(y), Inches(1.15), Inches(0.32))
    shape.fill.solid()
    shape.fill.fore_color.rgb = PANEL
    shape.line.color.rgb = color
    shape.line.width = Pt(1)
    tf = shape.text_frame
    tf.text = label
    p = tf.paragraphs[0]
    p.alignment = PP_ALIGN.CENTER
    p.font.size = Pt(11)
    p.font.bold = True
    p.font.color.rgb = color
    p.font.name = "Consolas"


# ---------- 1 cover ----------
s = slide()
text(s, 0.9, 2.0, 11.5, 0.5, "Cadence SPB 25.1", 20, ACCENT, True)
text(s, 0.9, 2.5, 11.5, 1.4, "接口实测：能不能被程序调用", 44, TEXT, True)
text(s, 0.9, 3.9, 11.5, 1.4,
     "SKILL 脚本 · 命令行批处理 · 制造导出 · 静态二进制\n"
     "12 项通过 / 1 项部分 / 2 项受阻", 20, DIM)
text(s, 0.9, 6.3, 11.5, 0.5, "2026-11-19 · 本机 SPB 25.1-2025-P001", 13, DIM)

# ---------- 2 environment ----------
s = slide()
text(s, 0.7, 0.5, 12, 0.6, "环境与组件盘点", 30, TEXT, True)
table(s, 0.7, 1.4, 12.0, 2.6, [
    ["组件", "可执行文件", "作用", "本次"],
    ["PCB Editor", "allegro.exe", "板级布局布线", "深测"],
    ["APD", "apd.exe", "封装 / 基板", "深测"],
    ["Sigrity Aurora", "aurora.exe", "板级 SI/PI", "深测"],
    ["OrCAD X Presto / SystemSI / SystemPI / TopWb", "orcadx.exe 等", "轻量 PCB / 系统分析", "盘点"],
], [4.2, 3.2, 2.6, 1.4])
text(s, 0.7, 4.4, 12, 0.5, "安装根  D:\\software\\Cadence\\SPB_25.1", 16, DIM)
text(s, 0.7, 4.9, 12, 0.5, "自动化辅助  ipc2581_out · extracta · artwork · nctape · allegro_batch", 16, DIM)
text(s, 0.7, 5.4, 12, 0.5, "离线文档  algcmdref · skillide · sip · sigxp · XAI_UG", 16, DIM)

# ---------- 3 matrix ----------
s = slide()
text(s, 0.7, 0.5, 12, 0.6, "接口路线：哪条通", 30, TEXT, True)
table(s, 0.7, 1.3, 12.0, 3.6, [
    ["组件", "路线", "入口", "结果"],
    ["PCB Editor", "GUI", "allegro.exe <board>", "VERIFIED"],
    ["PCB Editor", "无界面批处理", "-nograph -b -s", "BLOCKED: No licenses available"],
    ["PCB Editor", "SKILL", "skill load / axl*", "VERIFIED"],
    ["PCB Editor", "制造导出", "artwork / nctape / ipc2581", "VERIFIED"],
    ["APD", "SKILL", "同一份探针脚本", "VERIFIED"],
    ["Aurora", "分析工作流", "13 个内置 workflow", "PARTIAL"],
    ["PCB Editor", "常驻桥接", "ipcBeginProcess + TCP 9030", "VERIFIED"],
], [2.0, 3.0, 4.6, 2.4], 12)
text(s, 0.7, 5.5, 12, 0.9,
     "关键：四个转换 CLI 不签出 license；桥接让外部程序在 GUI 会话里随时读写。", 16, ACCENT)

# ---------- 4 results ----------
s = slide()
text(s, 0.7, 0.5, 12, 0.6, "实测数字", 30, TEXT, True)
cards = [
    ("56", "PCB Editor 器件"),
    ("110", "PCB Editor 网络"),
    ("4", "APD 封装器件"),
    ("18", "APD 网络"),
    ("4", "Gerber 层"),
    ("480", "钻孔数"),
]
for i, (v, k) in enumerate(cards):
    x = 0.7 + (i % 3) * 4.05
    y = 1.4 + (i // 3) * 1.6
    box = s.shapes.add_shape(1, Inches(x), Inches(y), Inches(3.7), Inches(1.3))
    box.fill.solid()
    box.fill.fore_color.rgb = PANEL
    box.line.color.rgb = RGBColor(0x23, 0x2A, 0x33)
    tf = box.text_frame
    tf.text = v
    p = tf.paragraphs[0]
    p.font.size = Pt(40)
    p.font.bold = True
    p.font.color.rgb = ACCENT
    p2 = tf.add_paragraph()
    p2.text = k
    p2.font.size = Pt(14)
    p2.font.color.rgb = DIM
text(s, 0.7, 4.9, 12, 0.5, "SKILL 探针：errset 包裹每条表达式，%L 输出，单点失败不中断", 15, DIM)
text(s, 0.7, 5.4, 12, 0.5, "二进制：allegro.exe 976 个 axl* 符号 / 9698 个导入 / 416812 条字符串", 15, DIM)
text(s, 0.7, 5.9, 12, 0.5, "apd.exe 与 aurora.exe 仅 43 个导入 —— 启动器壳", 15, DIM)

# ---------- 5 screenshots ----------
s = slide()
text(s, 0.7, 0.4, 12, 0.6, "证据截图", 30, TEXT, True)
for i, (name, cap) in enumerate([
    ("03_apd_layout_fulladd.png", "APD：4 个门电路封装"),
    ("06_pcb_editor_board.png", "PCB Editor：59 器件演示板"),
]):
    p = ROOT / "_shared" / "out" / name
    if p.exists():
        x = 0.7 + i * 6.2
        pic = s.shapes.add_picture(str(p), Inches(x), Inches(1.25), width=Inches(5.9))
        # keep aspect inside 4.6in height
        if pic.height > Inches(4.6):
            ratio = Inches(4.6) / pic.height
            pic.height = Inches(4.6)
            pic.width = int(pic.width * ratio)
        text(s, x, 6.15, 5.9, 0.4, cap, 13, DIM)

# ---------- 6 conclusion ----------
s = slide()
text(s, 0.7, 0.5, 12, 0.6, "结论与下一步", 30, TEXT, True)
pill(s, 0.7, 1.45, "VERIFIED", GOOD)
text(s, 2.1, 1.42, 10.5, 0.5, "GUI + SKILL 读写设计对象；TCP 桥接免 UI 操作；四个转换 CLI 免签出", 16, TEXT)
pill(s, 0.7, 2.25, "PARTIAL", WARN)
text(s, 2.1, 2.22, 10.5, 0.5, "Aurora 能启动并枚举 13 个工作流，未跑完求解，无公开批处理入口", 16, TEXT)
pill(s, 0.7, 3.05, "BLOCKED", BAD)
text(s, 2.1, 3.02, 10.5, 0.5, "-nograph -b 签不出 license；sendcmd 未能把命令送进目标会话", 16, TEXT)
text(s, 0.7, 4.1, 12, 0.5, "下一步", 22, ACCENT, True)
text(s, 0.7, 4.6, 12, 2.2,
     "1. 让 license 服务在 5280 常驻，恢复无人值守批处理\n"
     "2. 把 SKILL 探针扩到写操作：建板框 / 放件 / 布线 / 保存\n"
     "3. 用 Aurora 的 13 个工作流做一次 IR Drop 端到端\n"
     "4. 把制造导出封成统一 JSON 接口，接进现有的 PCB 适配层", 16, TEXT)

OUT.parent.mkdir(parents=True, exist_ok=True)
prs.save(str(OUT))
print(f"wrote {OUT} ({OUT.stat().st_size} bytes, {len(prs.slides.__iter__.__self__._sldIdLst)} slides)")
