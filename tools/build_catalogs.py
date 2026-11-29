#!/usr/bin/env python3
"""Build machine-readable catalogs for the Cadence SPB 25.1 handbook.

The script is intentionally read-only with respect to the Cadence install. It
writes derived CSV/JSON files under cadence/catalog and evidence/sources.
"""

from __future__ import annotations

import csv
import hashlib
import json
import mmap
import re
from datetime import datetime
from pathlib import Path


CADENCE = Path(__file__).resolve().parents[1]
INSTALL = Path(r"D:\software\Cadence\SPB_25.1")
CATALOG = CADENCE / "catalog"
EVIDENCE = CADENCE / "evidence"
ACCESS_DATE = "2026-11-24"


def write_csv(name: str, fields: list[str], rows: list[dict]) -> None:
    CATALOG.mkdir(parents=True, exist_ok=True)
    path = CATALOG / name
    with path.open("w", newline="", encoding="utf-8-sig") as fh:
        writer = csv.DictWriter(fh, fieldnames=fields, extrasaction="ignore")
        writer.writeheader()
        for row in rows:
            writer.writerow({k: row.get(k, "") for k in fields})
    print(f"{name}: {len(rows)} rows")


def read_text(path: Path) -> str:
    for enc in ("utf-8-sig", "utf-16", "gb18030", "latin-1"):
        try:
            return path.read_text(encoding=enc)
        except UnicodeDecodeError:
            continue
    return ""


def sha256(path: Path, limit: int | None = None) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        while True:
            block = fh.read(1024 * 1024)
            if not block:
                break
            h.update(block)
    return h.hexdigest()


def products() -> list[dict]:
    return [
        {
            "product_id": "SPB25.1",
            "product": "Cadence OrCAD X and Allegro X 25.1",
            "version": "25.1-2025; GUI 25.1-2025-P001",
            "install_root": str(INSTALL),
            "license_server": "5280@localhost",
            "status": "installed",
            "notes": "本机唯一安装的 Cadence 产品包；不包含 Virtuoso、Innovus 等 IC 产品。",
        },
        {
            "product_id": "ALLEGRO-X",
            "product": "Allegro X Products / Allegro X",
            "version": "25.1",
            "install_root": str(INSTALL),
            "license_server": "5280@localhost",
            "status": "installed",
            "notes": "PCB Editor、Router、Allegro 工具、制造与数据交换。",
        },
        {
            "product_id": "ALLEGRO-EDM",
            "product": "Allegro X Products / Allegro X EDM and Pulse",
            "version": "25.1",
            "install_root": str(INSTALL),
            "license_server": "5280@localhost",
            "status": "installed",
            "notes": "EDM/Pulse 项目与数据管理组件；需单独验证服务与授权。",
        },
        {
            "product_id": "APD",
            "product": "Allegro X Products / Allegro X Advanced Package Designer",
            "version": "25.1",
            "install_root": str(INSTALL),
            "license_server": "5280@localhost",
            "status": "installed",
            "notes": "APD、SiP Layout、封装基板、Wirebond、Die stack。",
        },
        {
            "product_id": "ORCAD-X",
            "product": "OrCAD X Products / OrCAD X",
            "version": "25.1",
            "install_root": str(INSTALL),
            "license_server": "5280@localhost",
            "status": "installed",
            "notes": "OrCAD X Standard / Professional / Professional Plus / Presto。",
        },
        {
            "product_id": "CAPTURE-CIS",
            "product": "OrCAD X Products / OrCAD X Capture CIS",
            "version": "25.1",
            "install_root": str(INSTALL),
            "license_server": "5280@localhost",
            "status": "installed",
            "notes": "Capture、CIS、原理图、网表、BOM、跨探测。",
        },
        {
            "product_id": "PSPICE",
            "product": "OrCAD X Products / PSpice",
            "version": "25.1",
            "install_root": str(INSTALL),
            "license_server": "5280@localhost",
            "status": "installed",
            "notes": "PSpice AD、PSpice AA、波形与模型工具。",
        },
    ]


APP_DESCRIPTIONS = {
    "allegro.exe": "Allegro X PCB Editor 主程序（板级布局/布线/约束/制造输出）",
    "apd.exe": "Advanced Package Designer / SiP Layout 启动器",
    "aurora.exe": "Sigrity Aurora 启动器（板级 SI/PI 工作流）",
    "orcadx.exe": "OrCAD X / Presto 启动器",
    "orcad.exe": "OrCAD 启动器",
    "Capture.exe": "OrCAD Capture / Capture CIS 原理图编辑器",
    "pspice.exe": "PSpice 仿真入口",
    "pspiceaa.exe": "PSpice Advanced Analysis 入口",
    "PSpiceExplorerSrvr.exe": "PSpice Explorer 结果浏览服务",
    "sigwave.exe": "PSpice / Sigrity 波形查看器",
    "SystemSI.exe": "Sigrity SystemSI 系统级串行/并行链路分析",
    "SystemPI.exe": "Sigrity SystemPI 系统级电源完整性",
    "SystemTI.exe": "Sigrity SystemTI 热完整性",
    "TopWb.exe": "Sigrity Topology Workbench 拓扑编辑与前仿真",
    "apr.exe": "Allegro PCB Router 引擎/命令层",
    "specctra.exe": "SPECCTRA / Allegro PCB Router 可执行入口",
    "dbdoctor.exe": "Allegro 数据库体检与修复命令行",
    "dbdoctor_ui.exe": "Allegro 数据库医生图形界面",
    "allegro_uprev.exe": "Allegro 数据库版本升级",
    "allegro_free_viewer.exe": "Allegro Free Viewer 只读查看器",
    "allegro_free_viewer_classic.exe": "Allegro Free Viewer Classic",
    "padstack_editor.exe": "Padstack Editor 焊盘栈编辑器",
    "libcreator.exe": "Library Creator 库创建器",
    "ModelEd.exe": "IBIS/模型编辑器",
    "modelintegrity.exe": "Model Integrity 模型检查",
    "pcb3d.exe": "PCB 3D 导出/查看入口",
    "3DVU.exe": "3D Viewer / 3D 可视化",
}


def application_rows() -> list[dict]:
    rows: list[dict] = []
    candidates: list[Path] = []
    for folder in [
        INSTALL / "tools" / "bin",
        INSTALL / "tools" / "bin" / "32bit",
        INSTALL / "tools" / "lcclient" / "bin",
        INSTALL / "tools" / "tutorial",
    ]:
        if folder.exists():
            candidates.extend(folder.glob("*.exe"))
    seen: set[Path] = set()
    for exe in sorted(candidates, key=lambda p: str(p).lower()):
        if exe in seen:
            continue
        seen.add(exe)
        rel = exe.relative_to(INSTALL).as_posix()
        name = exe.name
        desc = APP_DESCRIPTIONS.get(name, "")
        if not desc:
            if "capture" in rel.lower():
                desc = "OrCAD Capture 相关工具"
            elif "pspice" in rel.lower():
                desc = "PSpice 相关工具"
            elif "pcb" in rel.lower() or "allegro" in rel.lower():
                desc = "Allegro/PCB 相关工具"
            elif "sigrity" in rel.lower() or "system" in rel.lower():
                desc = "Sigrity/系统分析相关工具"
            else:
                desc = "安装目录中的可执行组件（用途需结合帮助或调用上下文）"
        category = "user-facing" if name in APP_DESCRIPTIONS else "helper-or-converter"
        if any(k in name.lower() for k in ("uninstall", "vc_redist", "dotnetfx", "crashreporter", "update")):
            category = "internal"
        rows.append(
            {
                "app_id": "APP-" + re.sub(r"[^A-Za-z0-9]+", "-", rel).strip("-")[:80],
                "application": name,
                "relative_path": rel,
                "size_bytes": exe.stat().st_size,
                "category": category,
                "purpose": desc,
                "license_route": "见机器/产品选择框；不要根据可执行文件存在推断已授权",
                "documentation_status": "已盘点",
                "source": str(exe),
            }
        )
    return rows


def command_rows() -> list[dict]:
    tgf = INSTALL / "doc" / "algcmdref" / "algcmdref.tgf"
    text = read_text(tgf)
    rows: list[dict] = []
    for line in text.splitlines():
        raw = line.strip()
        if not raw or raw.startswith("#") or "\t" not in raw:
            continue
        parts = raw.split("\t")
        name = parts[0].strip()
        if not name or name.startswith("#"):
            continue
        doc = parts[1].strip() if len(parts) > 1 else ""
        kind = parts[2].strip() if len(parts) > 2 else ""
        rows.append(
            {
                "command_id": name,
                "command": name,
                "aliases": "",
                "doc_target": doc,
                "doc_kind": kind,
                "ui_menu": "",
                "syntax_status": "索引已收录；随装正文缺失时为待证",
                "source": "doc/algcmdref/algcmdref.tgf",
            }
        )
    return rows


def skill_rows() -> list[dict]:
    names: set[str] = set()
    binary = INSTALL / "tools" / "bin" / "allegro.exe"
    if binary.exists():
        with binary.open("rb") as fh:
            with mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ) as mm:
                names.update(m.group(0).decode("ascii", "ignore") for m in re.finditer(rb"axl[A-Za-z0-9_]{2,}", mm))
    pe = CADENCE / "lab" / "probes" / "pcb-editor" / "05_Binary_RE" / "out" / "allegro_pe.json"
    if pe.exists():
        try:
            obj = json.loads(read_text(pe))
            names.update(obj.get("strings", {}).get("axl_top", []))
        except Exception:
            pass
    rows = []
    for name in sorted(names):
        rows.append(
            {
                "skill_function": name,
                "family": name.split("_")[0],
                "source": "PE 字符串/导入符号盘点，非完整签名",
                "signature_status": "名称已收录；签名与语义需查文档或实测",
                "test_status": "not-tested",
                "evidence_id": "E-SKILL-INDEX",
            }
        )
    return rows


def cli_rows() -> list[dict]:
    folder = INSTALL / "share" / "pcb" / "batchhelp"
    rows: list[dict] = []
    for txt in sorted(folder.glob("*.txt")):
        name = txt.stem
        body = read_text(txt).strip()
        lines = [ln.strip() for ln in body.splitlines() if ln.strip()]
        description = ""
        for line in lines[:8]:
            if not line.lower().startswith(("usage", "syntax", "command line", "options")):
                description = line
                break
        rows.append(
            {
                "tool": name + ".exe",
                "batchhelp": txt.name,
                "purpose": description[:240],
                "usage_excerpt": " | ".join(lines[:6])[:500],
                "input_expectation": "见 batchhelp 原文",
                "output_expectation": "见 batchhelp 原文",
                "test_status": "not-tested",
                "evidence_id": "",
            }
        )
    return rows


def file_format_rows() -> list[dict]:
    formats = [
        (".brd", "Allegro PCB 设计数据库", "Allegro PCB Editor", "PCB", ".brd", "内部数据库；不能当普通文本编辑"),
        (".mcm", "APD/MCM 封装设计数据库", "APD/SiP", "package", ".mcm", "打开时通常需要同目录工程上下文"),
        (".sip", "SiP 设计数据库", "SiP Layout", "package", ".sip", "面板/封装上下文"),
        (".dsn", "OrCAD Capture 原理图工程数据库", "Capture", "schematic", ".dsn", "不是 SPECCTRA 的 .dsn"),
        (".opj", "OrCAD 工程文件", "Capture/PSpice", "project", ".opj", "以工程串联原理图、仿真设置"),
        (".dra", "Allegro 符号/封装绘图", "PCB Editor/APD", "library", ".dra", "常与 .psm/.pad 配套"),
        (".psm", "Allegro 封装符号", "PCB Editor", "library", ".psm", "放置器件时需要"),
        (".pad", "焊盘栈定义", "Padstack Editor", "library", ".pad", "连接 padstack 名称与几何"),
        (".dml", "Sigrity 设计模型", "Sigrity", "analysis", ".dml", "brd2dml 等生成"),
        (".dsn (SPECCTRA)", "SPECCTRA 设计交换", "PCB Router", "router", ".dsn", "与 OrCAD .dsn 同名但格式不同"),
        (".rte", "SPECCTRA 走线结果", "PCB Router", "router", ".rte", "可回灌到 Allegro"),
        (".ses", "SPECCTRA session 结果", "PCB Router", "router", ".ses", "常见布线交换文件"),
        (".wir", "SPECCTRA 内部布线检查点", "PCB Router", "router", ".wir", "bestsave 写入"),
        (".sts", "SPECCTRA 状态/报告", "PCB Router", "report", ".sts", "pass 表与完成率"),
        (".art", "Gerber RS-274X 光绘", "artwork", "manufacturing", ".art", "每层一个文件"),
        (".drl", "Excellon 钻孔", "nctape", "manufacturing", ".drl", "刀具与孔表需核对"),
        (".xml (IPC-2581)", "IPC-2581 制造数据包", "ipc2581_out/in", "exchange", ".xml", "BOM/网络/叠层/钻孔可选"),
        (".ipc", "IPC-356 测试网表", "ipc356_out", "exchange", ".ipc", "裸板测试"),
        (".idx", "IDX 机械交换", "idx_out", "exchange", ".idx", "结构/热设计"),
        (".step/.stp", "STEP 三维交换", "step_out/pcb3d", "exchange", ".step", "装配/结构"),
        (".idf", "IDF 机械交换", "idf_out/idf_in", "exchange", ".idf", "板框与高度"),
        (".odb", "ODB++ 制造交换", "odbpp_in", "exchange", ".odb", "导入侧支持"),
        (".tcfx", "Allegro 工艺/约束交换", "techfile", "exchange", ".tcfx", "叠层与规则"),
        (".csv", "表格/报告", "report/导出", "report", ".csv", "字段随报告代码变化"),
        (".log/.out/.err", "运行日志", "全部工具", "evidence", ".log", "保留原始输出作为证据"),
    ]
    return [
        {
            "format_id": "FMT-" + re.sub(r"[^A-Za-z0-9]+", "-", ext).strip("-"),
            "extension": ext,
            "purpose": purpose,
            "producer_consumer": who,
            "category": cat,
            "canonical_example": example,
            "notes": notes,
        }
        for ext, purpose, who, cat, example, notes in formats
    ]


def license_rows() -> list[dict]:
    data = [
        ("ALLEGRO", "Allegro PCB Editor", "5", "Allegro Enterprise PCB Designer", "历史 GUI 可签出；2026-11-24 端口未监听，打开设计 blocked"),
        ("ORCADX", "OrCAD X / Presto", "3", "OrCAD X Professional Plus", "产品框可枚举；当前未继续打开主会话"),
        ("APD", "APD / SiP", "4", "Allegro X APD Expert", "历史布局会话成功；2026-11-24 选择后无许可"),
        ("ROUTER", "Allegro PCB Router", "24", "Allegro PCB Router 256U L", "按容量和选项区分；历史 6U 批处理成功"),
        ("AURORA", "Sigrity Aurora", "2", "Sigrity Aurora PCB Analysis Token (2)", "历史 13 工作流枚举；2026-11-24 选择后无许可"),
        ("SYSTEMSI", "SystemSI / Topology Workbench", "12", "Sigrity Enterprise / SystemSI Suite", "产品框可枚举"),
        ("SYSTEMPI", "SystemPI", "4", "Advanced PI II", "产品框可枚举"),
        ("CAPTURE", "Capture / Capture CIS", "13（本机对话框）", "OrCAD X Capture and CIS", "产品选择框随许可变化"),
    ]
    return [
        {
            "license_id": lid,
            "product": product,
            "observed_choices": choices,
            "highest_or_representative": top,
            "notes": notes,
            "source": "本机启动器/随装 batchhelp；以实际签出为准",
        }
        for lid, product, choices, top, notes in data
    ]


def source_rows() -> list[dict]:
    official = [
        ("Cadence PCB Design and Analysis", "https://www.cadence.com/en_US/home/tools/pcb-design-and-analysis.html", "产品总览与能力入口"),
        ("OrCAD X", "https://www.cadence.com/en_US/home/tools/pcb-design-and-analysis/orcad.html", "原理图、布局、仿真与制造流程"),
        ("PSpice", "https://www.cadence.com/en_US/home/tools/pcb-design-and-analysis/analog-mixed-signal-simulation/pspice.html", "模拟/混合信号仿真"),
        ("Allegro X Design Platform", "https://www.cadence.com/en_US/home/tools/pcb-design-and-analysis/allegro-x-design-platform.html", "PCB/系统设计平台"),
        ("Allegro X Advanced Package Designer", "https://www.cadence.com/en_US/home/tools/ic-package-design-and-analysis/ic-package-design/allegro-x-advanced-designer.html", "封装/基板设计"),
        ("Sigrity X Platform", "https://www.cadence.com/en_US/home/tools/sigrity-x.html", "SI/PI/热与互连分析"),
    ]
    rows = []
    for title, url, use in official:
        rows.append(
            {
                "source_id": "SRC-" + str(len(rows) + 1).zfill(2),
                "kind": "official",
                "title": title,
                "url_or_path": url,
                "accessed": ACCESS_DATE,
                "used_for": use,
                "snapshot": "",
                "notes": "公开页面；不登录支持中心。",
            }
        )
    local = [
        ("Allegro 命令参考索引", "doc/algcmdref/algcmdref.tgf", "全部命令名"),
        ("PCB 批处理帮助", "share/pcb/batchhelp", "CLI 参数与输入输出"),
        ("SPECCTRA 帮助索引", "doc/specctra/specctra.tgf", "Router 菜单/阶段"),
        ("Capture 用户指南索引", "doc/cap_ug/cap_ug.tgf", "Capture 功能族"),
        ("约束管理器索引", "doc/consmgr/consmgr.tgf", "约束功能"),
        ("库管理器索引", "doc/libManager/libManager.tgf", "库管理"),
        ("Sigrity/SigXP 索引", "doc/sigxp/sigxp.tgf", "SI 分析"),
        ("Topology Workbench 索引", "doc/topxp/topxp.tgf", "拓扑"),
        ("安装组件清单", "compnts.dat", "产品组"),
        ("安装日志", "InstLogSpb11192026_221119.txt", "安装事实"),
    ]
    for title, path, use in local:
        rows.append(
            {
                "source_id": "SRC-" + str(len(rows) + 1).zfill(2),
                "kind": "local",
                "title": title,
                "url_or_path": str(INSTALL / path),
                "accessed": ACCESS_DATE,
                "used_for": use,
                "snapshot": "",
                "notes": "本机随装资料；部分 tgf 指向未落盘的 FAQ 占位页。",
            }
        )
    return rows


def _feature(
    product: str,
    app: str,
    module: str,
    feature: str,
    purpose: str,
    inputs: str,
    outputs: str,
    notes: str,
    ui: str = "",
    cli: str = "",
    skill: str = "",
    modes: str = "GUI",
    status: str = "indexed",
    evidence: str = "",
) -> dict:
    return {
        "product": product,
        "application": app,
        "module": module,
        "feature": feature,
        "ui_path": ui,
        "cli_entry": cli,
        "skill_api": skill,
        "purpose": purpose,
        "inputs": inputs,
        "outputs": outputs,
        "preconditions": "已安装对应产品并签出可用许可" if modes != "CLI" else "工具存在；按批处理帮助提供输入",
        "side_effects": "修改设计/生成文件；在副本上运行" if modes != "CLI" else "在工作目录生成文件或日志",
        "notes": notes,
        "automation_modes": modes,
        "test_status": status,
        "evidence_id": evidence,
    }


def feature_rows() -> list[dict]:
    rows: list[dict] = []
    add = rows.append

    # Capture / CIS
    cap = "Capture / Capture CIS"
    add(_feature(cap, "Capture.exe", "启动", "产品档位选择", "选择当前可签出的 Capture/CIS/OrCAD 套件", "许可证服务、产品列表", "Capture 会话与可用命令集", "列表随许可变化；自动化应先枚举并选择固定项", "启动对话框", modes="GUI", status="verified", evidence="E-GUI-CAPTURE-PRODUCT"))
    add(_feature(cap, "Capture.exe", "工程", "新建/打开工程", "以 .opj 组织原理图、库与输出", ".opj/.dsn、库路径", "工程会话、设计缓存", ".opj 与 .dsn 不可混淆；移动工程要带全部依赖", "File > Open/New > Project", modes="GUI", status="indexed"))
    add(_feature(cap, "Capture.exe", "原理图", "器件放置", "从库中放置符号并建立参考位号", "库符号、器件参数", "原理图器件实例", "库路径/封装映射缺失会导致后续网表失败", "Place > Part", modes="GUI"))
    add(_feature(cap, "Capture.exe", "原理图", "导线/总线/网络标签", "建立电气连接并命名网络", "引脚、网络名、页内/跨页连接", "连接关系与网络名", "网络名是 PCB 约束和网表的关键；避免自动名漂移", "Place > Wire/Bus/Net Alias", modes="GUI"))
    add(_feature(cap, "Capture.exe", "原理图", "层次块与端口", "用层次化方式复用子电路", "层次块、端口、子页", "层次网表与可复用模块", "端口方向与层次引脚必须一致", "Place > Hierarchical Block", modes="GUI"))
    add(_feature(cap, "Capture.exe", "库", "CIS 器件搜索与属性", "从元件信息系统选取器件与供应链属性", "CIS 数据库、ODBC、物料字段", "器件实例与 BOM 字段", "CIS 连接失败时仍可用本地库，但供应商字段缺失", "Place > Database Part", modes="GUI"))
    add(_feature(cap, "Capture.exe", "设计检查", "电气规则检查（ERC）", "发现悬空、驱动冲突、单端网络等问题", "原理图连接与器件规则", "ERC 报告与标记", "先解决库/端口问题再导出网表", "Tools > Design Rules Check", modes="GUI"))
    add(_feature(cap, "Capture.exe", "输出", "网表生成", "生成 Allegro/PSpice/其他工具所需的连接网表", "原理图、封装映射、网表格式", "网表目录（pstxnet.dat 等）", "封装名、器件属性与版本必须匹配目标工具", "Tools > Create Netlist", cli="Capture 命令行/脚本受产品支持限制", modes="GUI|CLI", status="partial"))
    add(_feature(cap, "Capture.exe", "输出", "BOM 导出", "按属性生成物料清单与变体", "器件属性、BOM 模板、变体设置", "BOM CSV/XLSX/报告", "字段和分组由模板决定；先确认 DNP/替代料", "Reports > Bill of Materials", modes="GUI"))
    add(_feature(cap, "Capture.exe", "布局协同", "与 Allegro 交叉探测", "在原理图与 PCB 之间定位器件/网络", "已链接的 Capture 工程与 PCB", "选中对象、交叉高亮", "需要一致的 design name 和 netlist 状态", "Access > Cross Probe", modes="GUI"))
    add(_feature(cap, "Capture.exe", "输出", "PDF/打印", "生成可审阅原理图 PDF 或打印件", "原理图页、打印设置", "PDF/打印文件", "检查页边框、网络标签和隐藏属性", "File > Print/Export", modes="GUI"))
    add(_feature(cap, "Capture.exe", "自动化", "Tcl/命令与工程数据访问", "批量做工程检查、属性修改或网表导出", "Capture 自动化脚本、工程对象", "日志、修改后的工程/导出文件", "GUI 仍可能需要产品选择；先备份工程", "Tools > Scripts", modes="GUI|CLI", status="partial"))

    # PSpice
    psp = "PSpice / PSpice AA"
    add(_feature(psp, "pspice.exe", "启动", "PSpice 产品选择", "选择 AD、AA 或套件档位", "许可产品列表", "PSpice 会话与可用分析集", "不同档位影响高级分析入口", "启动对话框", modes="GUI", status="indexed"))
    add(_feature(psp, "pspice.exe", "模型", "模型库与模型参数", "为器件绑定 .model/.lib/.subckt", "模型文件、器件符号、参数", "可仿真网表与模型实例", "模型路径和 pin mapping 错会导致拓扑错误", "Place > PSpice Component", modes="GUI"))
    add(_feature(psp, "pspice.exe", "分析", "直流工作点（Bias Point）", "求静态工作点、节点电压和支路电流", "原理图/网表、DC 源", "工作点结果、.out", "先确认收敛和浮空节点", "PSpice > New Simulation Profile > Bias Point", modes="GUI"))
    add(_feature(psp, "pspice.exe", "分析", "直流扫描（DC Sweep）", "扫描电源/参数并观察直流转移特性", "扫描源、范围、步长", "DC 曲线、数据文件", "避免扫描范围导致器件模型失真", "Simulation Settings > DC Sweep", modes="GUI"))
    add(_feature(psp, "pspice.exe", "分析", "交流扫描（AC Sweep）", "求小信号频率响应、增益与相位", "AC 源、频率范围、每十倍频点数", "幅频/相频曲线", "需要正确设置 AC magnitude；非线性器件用工作点线性化", "Simulation Settings > AC Sweep", modes="GUI"))
    add(_feature(psp, "pspice.exe", "分析", "瞬态分析（Time Domain）", "观察时域波形、开关和瞬态响应", "瞬态源、停止时间、最大步长", "波形数据、.out", "步长过大会漏掉尖峰；长仿真注意磁盘", "Simulation Settings > Time Domain", modes="GUI"))
    add(_feature(psp, "pspice.exe", "分析", "噪声分析", "计算输入/输出噪声谱", "噪声源、输出节点、频率范围", "噪声曲线与积分噪声", "需要明确参考源和带宽", "Simulation Settings > Noise", modes="GUI"))
    add(_feature(psp, "pspice.exe", "分析", "温度/参数扫描", "评估温度、元件容差或参数变化", "温度列表、参数范围", "多组波形/报告", "结果文件可能很大；只保留关键节点", "Simulation Settings > Temperature/Sweep", modes="GUI"))
    add(_feature(psp, "pspice.exe", "测量", "波形与游标测量", "查看节点波形并测量峰值、上升时间、频率等", "仿真数据、信号选择", "波形、测量值", "测量函数依赖信号类型和单位", "View > Waveform / Measurements", modes="GUI"))
    add(_feature(psp, "pspice.exe", "高级分析", "蒙特卡洛/最坏情况", "评估参数容差下的良率与边界", "容差分布、样本数、性能指标", "统计报告、良率/直方图", "样本数和模型分布决定运行时间", "PSpice AA > Monte Carlo", modes="GUI", status="partial"))
    add(_feature(psp, "pspice.exe", "高级分析", "灵敏度与优化", "识别关键参数并优化目标/约束", "设计变量、目标、约束、初始值", "灵敏度排序、优化结果", "优化可能改变设计变量；必须在副本上运行", "PSpice AA > Sensitivity/Optimizer", modes="GUI", status="partial"))
    add(_feature(psp, "pspice.exe", "高级分析", "Smoke/应力检查", "检查器件在工况下的电压/功率/温度降额", "降额规则、器件应力模型", "违规清单与应力报告", "需要完整模型和降额库；结果依赖工况", "PSpice AA > Smoke", modes="GUI", status="partial"))
    add(_feature(psp, "pspice.exe", "输出", "网表/仿真日志", "以文本方式复现和分析仿真", "原理图或 .cir 网表", ".cir/.out/.log", "PSpice 网表可作为无界面回归入口", "PSpice > Create Netlist", cli="psp_cmd.exe", modes="GUI|CLI", status="partial"))

    # PCB Editor
    pcb = "Allegro X PCB Editor"
    add(_feature(pcb, "allegro.exe", "启动", "产品选择与版本", "选择 PCB 产品档位并打开数据库", "许可产品列表、.brd", "PCB Editor 会话", "-nograph 批处理在本机曾因许可失败；GUI 会话可用", "启动对话框", modes="GUI", status="verified", evidence="E-PCB-GUI"))
    add(_feature(pcb, "allegro.exe", "数据模型", "设计对象查询", "读取器件、网络、引脚、DRC、层与属性", "已打开的 .brd", "对象清单、属性、计数", "SKILL 返回值可能是 list，格式化用 %L 而非 %s", "SKILL 命令行", skill="axlDBGetDesign / axlDBGetDesignObjects", modes="GUI|SKILL", status="verified", evidence="E-PCB-SKILL"))
    add(_feature(pcb, "allegro.exe", "板级设置", "板框与叠层", "定义板框、层叠、材料和厚度", "板框几何、叠层参数", "设计叠层与截面", "制造输出和阻抗计算依赖正确叠层", "Setup > Cross-section / Outlines", modes="GUI"))
    add(_feature(pcb, "allegro.exe", "布局", "手动/自动放置", "摆放器件并检查密度/连接关系", "器件清单、板框、布局规则", "器件位置与布局报告", "自动布局需要约束和可布性评估", "Place > Manually/Auto Place", modes="GUI", status="partial"))
    add(_feature(pcb, "allegro.exe", "布局", "引脚交换/门交换", "优化引脚或门分配以改善布线", "器件引脚/门定义、交换规则", "更新后的连接关系", "会改变网表映射，必须回写原理图或记录 ECO", "Place > Swap", modes="GUI", status="partial"))
    add(_feature(pcb, "allegro.exe", "约束", "Constraint Manager 规则", "定义间距、线宽、过孔、差分、等长和区域规则", "网络/器件/区域、规则值", "约束数据库与 DRC 依据", "规则优先级和区域覆盖容易冲突", "Setup > Constraints > Constraint Manager", modes="GUI", status="partial"))
    add(_feature(pcb, "allegro.exe", "布线", "交互式布线", "手工或半自动连接网络", "网络、引脚、层、线宽/过孔规则", "Cline、Via、连接关系", "推挤/滑动会改变邻近走线；注意锁定对象", "Route > Connect", modes="GUI", status="partial"))
    add(_feature(pcb, "allegro.exe", "布线", "扇出", "为 BGA/高密度器件生成 escape 过孔和短线", "器件、过孔规则、扇出方向", "Fanout 走线与过孔", "扇出失败会造成后续自动布线不可达", "Route > Fanout", modes="GUI|CLI", status="partial"))
    add(_feature(pcb, "allegro.exe", "布线", "自动布线接口", "把设计交给 Allegro PCB Router/外部 router", "导出 DSN、规则、层映射", "RTE/SES 或回灌结果", "需要先完成器件放置和规则；回灌前备份", "Route > Automatic Router", modes="GUI|CLI", status="verified", evidence="E-ROUTER-DEMO"))
    add(_feature(pcb, "allegro.exe", "铜皮", "动态/静态铜与挖空", "建立电源地铜皮、禁布区、孤岛和避让", "铜皮边界、网络、优先级、避让规则", "Shape 对象与更新后的铜皮", "动态铜更新可能改变几何；保存前检查孤岛", "Shape > Polygon/Rect", modes="GUI"))
    add(_feature(pcb, "allegro.exe", "高速", "差分对与等长", "定义差分对、相位/长度匹配与蛇形", "差分对规则、目标长度、拓扑", "差分走线、Delay Tune 对象", "参考层和回流路径与线长同样重要", "Route > Differential Pair / Delay Tune", modes="GUI", status="partial"))
    add(_feature(pcb, "allegro.exe", "高速", "阻抗/回流路径检查", "查看叠层阻抗、参考平面和跨分割", "叠层、网络、平面", "阻抗/回流检查报告", "跨分割和参考层切换是常见隐患", "Setup / Analysis", modes="GUI|CLI", status="partial"))
    add(_feature(pcb, "allegro.exe", "检查", "在线 DRC/批量 DRC", "检查间距、物理、电气和制造规则", "规则数据库、设计几何", "DRC 标记/报告", "DRC 过期不等于无错误；输出前重新更新", "Display > Status / Tools > DRC", skill="axlDRCUpdate", modes="GUI|SKILL", status="verified", evidence="E-PCB-DRC"))
    add(_feature(pcb, "allegro.exe", "检查", "测试点与 DFM", "添加测试点并检查可制造性", "网络、测试点规则、DFM 规则", "测试点、DFM 报告", "测试点会占用布线空间；需与夹具确认", "Manufacture > Test Prep / DFM", modes="GUI", status="partial"))
    add(_feature(pcb, "allegro.exe", "输出", "Gerber/钻孔/IPC/PDF", "把设计转换为制造与装配交付物", ".brd、art_param、film/层配置", ".art/.drl/.xml/.pdf", "输出前确认叠层、钻孔表、板框和 DRC", "Manufacture > Artwork/NC/Export", cli="artwork.exe; nctape.exe; ipc2581_out.exe; pdf_out.exe", modes="CLI|GUI", status="verified", evidence="E-MFG-BASIC"))
    add(_feature(pcb, "allegro.exe", "自动化", "SKILL 持久会话桥", "通过外部 TCP helper 在常驻 GUI 中查询/修改设计", "SKILL 表达式、helper 地址、设计副本", "JSON/文本响应、修改后的设计", "路径含空格会拆断 ipcBeginProcess；helper 放无空格目录", "SKILL load + TCP", skill="ipcBeginProcess", modes="GUI|SKILL|TCP", status="verified", evidence="E-PCB-BRIDGE"))

    # Router
    router = "Allegro PCB Router / SPECCTRA"
    add(_feature(router, "specctra.exe", "启动", "Router 产品选择", "选择 Router 容量/选项档位", "许可产品列表", "Router 会话", "容量档位限制层数/引脚；自动化需固定选择项", "启动对话框", modes="GUI", status="verified", evidence="E-ROUTER-DEMO"))
    add(_feature(router, "specctra.exe", "输入", "DSN 导入", "读取 SPECCTRA 设计与层映射", ".dsn、规则、器件/网络", "Router 内部设计", "OrCAD 的 .dsn 不是 SPECCTRA .dsn；必须由 PCB Editor 导出", "File > Import", cli="specctra.exe design.dsn", modes="GUI|CLI", status="verified", evidence="E-ROUTER-DEMO"))
    add(_feature(router, "specctra.exe", "预处理", "Fanout", "为高密度器件生成扇出和过孔", "器件、网络、via/grid 规则", "fanout 走线、via、状态", "Fanout 可能占用通道；先看未连接数", "AutoRoute > Pre-Route Fanout", cli="fanout 5", modes="GUI|CLI", status="verified", evidence="E-ROUTER-DEMO"))
    add(_feature(router, "specctra.exe", "布线", "Route passes", "按 guide/assign/push 迭代减少冲突", "DSN、规则、pass 次数", "RTE/WIR、pass 报告", "pass 是协商式收敛，不是一次成功", "AutoRoute > Route", cli="route 25 / route 50 16", modes="GUI|CLI", status="verified", evidence="E-ROUTER-DEMO"))
    add(_feature(router, "specctra.exe", "清理", "Clean", "减少过孔、整理走线并修复可清理问题", "已布线设计", "清理后的 WIR/RTE", "Clean 也可能产生 Fail；检查最终 STS", "AutoRoute > Clean", cli="clean 2 / clean 4", modes="GUI|CLI", status="verified", evidence="E-ROUTER-DEMO"))
    add(_feature(router, "specctra.exe", "后处理", "Testpoints/Miter/Shield/Spread", "测试点、倒角、屏蔽和线距扩散", "后处理规则", "后处理走线与报告", "后处理可能破坏已满足的规则；逐项回归 DRC", "AutoRoute > Post Route", cli="post_route_*", modes="GUI|CLI", status="partial"))
    add(_feature(router, "specctra.exe", "输出", "RTE/SES 回灌", "把布线结果交回 PCB Editor", "Router 结果、层映射", ".rte/.ses、回灌后的 .brd", "回灌前保留基线；检查网络/层/过孔映射", "File > Export", cli="write routes <file>.rte", modes="CLI|GUI", status="verified", evidence="E-ROUTER-DEMO"))
    add(_feature(router, "specctra.exe", "自动化", "do 脚本与状态文件", "无界面回放扇出/布线/清理流程", ".do、DSN、产品选择", ".sts/.wir/.rte、stdout", "用 -quit；产品选择框需预处理；超时和失败要保留", "CLI", cli="specctra.exe design.dsn -do trace.do -quit", modes="CLI", status="verified", evidence="E-ROUTER-DEMO"))

    # APD
    apd = "APD / SiP Layout"
    add(_feature(apd, "apd.exe", "启动", "APD 产品选择", "选择 APD/SiP 产品档位", "许可产品列表", "APD 会话", "4 档；不同档位影响 Die/Wirebond/RF 等功能", "启动对话框", modes="GUI", status="verified", evidence="E-APD-GUI"))
    add(_feature(apd, "apd.exe", "工程", "封装工程打开", "打开 .mcm/.sip 及同目录工程上下文", "完整工程目录，不只是数据库文件", "封装布局画布与器件表", "只拷 .mcm 可能打开空画布", "File > Open", modes="GUI", status="verified", evidence="E-APD-GUI"))
    add(_feature(apd, "apd.exe", "Die", "Die 与堆叠", "放置裸片、叠层、腔体和互连", "Die 定义、叠层/间隙规则", "Die stack、3D 关系", "需要明确 die 朝向、坐标系和 bond pad", "Place > Die / Stack", modes="GUI", status="partial"))
    add(_feature(apd, "apd.exe", "互连", "Wirebond", "建立 die 到基板/引脚的引线键合", "bond finger、pad、线弧参数", "Wirebond 几何与网络", "线弧/间距/跨线是主要 DRC 来源", "Route > Wirebond", modes="GUI", status="partial"))
    add(_feature(apd, "apd.exe", "互连", "Flip-chip/Bump", "建立凸点、RDL 和倒装互连", "bump map、die pad、基板 pad", "Bump/RDL 连接", "bump 阵列与 escape 必须协同", "Place/Route > Flip Chip", modes="GUI", status="partial"))
    add(_feature(apd, "apd.exe", "基板", "Substrate/BGA", "定义基板叠层、球阵列和逃线", "叠层、球图、过孔规则", "BGA balls、基板走线", "球径/间距与制造能力需匹配", "Setup / Place > BGA", modes="GUI", status="partial"))
    add(_feature(apd, "apd.exe", "检查", "封装 DRC/DFM", "检查键合、腔体、间距和基板制造规则", "封装几何、规则", "DRC/DFM 报告", "封装规则与板级规则不同", "Tools > DRC/DFM", skill="axlDRCUpdate", modes="GUI|SKILL", status="verified", evidence="E-APD-SKILL"))
    add(_feature(apd, "apd.exe", "输出", "封装制造交换", "导出基板/装配/封装数据", "封装设计、层/格式配置", "Gerber/IPC/STEP 等", "先确认输出层与 die/bond 表达", "Manufacture/Export", modes="GUI|CLI", status="partial"))
    add(_feature(apd, "apd.exe", "自动化", "SKILL 对象读取", "读取器件/网络/DRC，做批量检查", "已打开的封装、SKILL 探针", "文本/JSON 统计", "与 PCB Editor 共用 SKILL 对象模型但对象类型不同", "SKILL 命令行", skill="axlDBGetDesign", modes="GUI|SKILL", status="verified", evidence="E-APD-SKILL"))

    # Sigrity
    sig = "Sigrity Aurora / SystemSI / SystemPI / SystemTI / Topology Workbench"
    add(_feature(sig, "aurora.exe", "启动", "Aurora 产品选择", "选择 Aurora PCB Analysis 或 token", "许可产品列表", "Aurora 会话", "Token 是并发授权语义，不等于功能档位", "启动对话框", modes="GUI", status="verified", evidence="E-AURORA-GUI"))
    add(_feature(sig, "aurora.exe", "数据准备", "Design Setup", "材料、叠层、DC 网络、器件、XNet、差分对准备", ".brd/.dml、叠层/材料", "可分析设计数据", "材料/叠层缺失会让阻抗和 IR Drop 失真", "Workflow > Design Setup", modes="GUI", status="partial"))
    add(_feature(sig, "aurora.exe", "SI", "Impedance", "检查传输线/过孔阻抗与不连续", "叠层、材料、网络、参考平面", "阻抗曲线/报告", "需要正确激励和参考平面", "Workflow > Impedance", modes="GUI", status="partial"))
    add(_feature(sig, "aurora.exe", "SI", "Coupling/Crosstalk", "评估相邻网络耦合与串扰", "网络、层、间距、激励", "耦合/串扰报告", "端口与激励定义决定可比性", "Workflow > Coupling/Crosstalk", modes="GUI", status="partial"))
    add(_feature(sig, "aurora.exe", "SI", "Reflection/Return Path", "检查反射和回流路径", "网络、参考平面、端口", "S 参数/眼图/回流报告", "跨分割与参考层切换是关键", "Workflow > Reflection/Return Path", modes="GUI", status="partial"))
    add(_feature(sig, "aurora.exe", "PI", "IR Drop / DC Resistance", "计算直流压降和电源网络电阻", "DC 网络、电流源、铜皮/过孔", "IR Drop/电阻报告", "电流负载与铜厚设置必须合理", "Workflow > IR Drop/DC Resistance", modes="GUI", status="partial"))
    add(_feature(sig, "aurora.exe", "PI", "Power Inductance", "评估电源分配网络的局部电感", "PDN 几何、端口", "电感/阻抗结果", "端口参考与网格精度影响结果", "Workflow > Power Inductance", modes="GUI", status="partial"))
    add(_feature(sig, "aurora.exe", "热", "Thermal", "板级热分析入口", "功耗、材料、边界条件", "温度分布", "需要热参数和边界条件；不是纯几何检查", "Workflow > Thermal", modes="GUI", status="partial"))
    add(_feature(sig, "aurora.exe", "模型", "Topology/Interconnect Model Extraction", "抽取拓扑与互连模型", "设计网络、叠层、材料", "拓扑、S 参数/DML", "模型端口和参考平面必须记录", "Workflow > Topology Extraction", modes="GUI", status="partial"))
    add(_feature(sig, "SystemSI.exe", "启动/分析", "SystemSI 产品选择", "选择串行/并行链路或套件授权", "许可产品列表", "SystemSI 会话", "需模型/拓扑；直接打开板级设计未必够", "启动对话框", modes="GUI", status="partial"))
    add(_feature(sig, "SystemSI.exe", "链路", "串行/并行链路仿真", "搭建 TX-通道-RX 拓扑并求眼图/浴盆", "IBIS-AMI/IBIS、S 参数、拓扑", "眼图、浴盆、通道报告", "模型版本/开关条件必须记录", "SystemSI workspace", modes="GUI", status="partial"))
    add(_feature(sig, "SystemPI.exe", "电源", "PDN 阻抗/直流分析", "系统级电源完整性与 PDN 评估", "叠层、PDN、负载、模型", "阻抗/压降/报告", "负载和去耦模型决定结果", "SystemPI workspace", modes="GUI", status="partial"))
    add(_feature(sig, "SystemTI.exe", "热", "系统热完整性", "评估封装/板/系统的温度分布", "功耗、材料、边界条件", "热图/温度报告", "边界条件和功耗场景必须明确", "SystemTI workspace", modes="GUI", status="partial"))
    add(_feature(sig, "TopWb.exe", "拓扑", "Topology Workbench", "编辑拓扑、分配模型和预仿真", "网络拓扑、模型库", "拓扑方案与预仿真结果", "拓扑与 PCB 实现要保持同步", "TopWb workspace", modes="GUI", status="partial"))

    # Library and data
    lib = "Library / Padstack / DB Doctor / Viewer"
    add(_feature(lib, "libcreator.exe", "库", "Library Creator", "建立/维护符号、封装、库结构", "库服务器/本地库、器件数据", "库对象与索引", "库路径和权限是首要问题", "Library Creator", modes="GUI", status="partial"))
    add(_feature(lib, "padstack_editor.exe", "焊盘", "Padstack Editor", "定义焊盘、钻孔、阻焊/钢网和过孔栈", "焊盘几何、层、钻孔参数", ".pad 与焊盘栈", "制造能力和层映射必须匹配", "Padstack Editor", modes="GUI", status="indexed"))
    add(_feature(lib, "dbdoctor.exe", "数据库", "DB Doctor 检查/修复", "检查数据库一致性并生成修复副本", ".brd/.mcm 副本", "检查日志、修复后的数据库", "修复前备份；-drc 会产生新文件", "dbdoctor -check_only / -drc", cli="dbdoctor.exe", modes="CLI", status="verified", evidence="E-DBDOCTOR"))
    add(_feature(lib, "allegro_free_viewer.exe", "查看", "Free Viewer", "只读查看 PCB/封装设计", ".brd/.mcm", "可视化视图", "只能查看，不能替代编辑器签出", "Free Viewer", modes="GUI", status="indexed"))
    add(_feature(lib, "ModelEd.exe", "模型", "Model Editor", "编辑/生成 IBIS 等模型", "IBIS/模型文件、器件参数", "模型文件/报告", "模型语法和 pin mapping 必须验证", "Model Editor", modes="GUI", status="indexed"))
    add(_feature(lib, "modelintegrity.exe", "模型", "Model Integrity", "检查模型语法、接口和兼容性", "IBIS/模型文件", "检查报告", "模型通过语法检查不等于通过通道仿真", "Model Integrity", modes="GUI", status="indexed"))

    # Manufacturing and exchange
    mfg = "制造与交换 CLI"
    mfg_features = [
        ("artwork", "artwork.exe", "Gerber 光绘", ".brd + art_param.txt + film", ".art 每层 + photoplot.log", "需要 cwd 下 art_param.txt；层配置缺失会失败或漏层"),
        ("nctape", "nctape.exe", "Excellon 钻孔", ".brd、钻孔定义", ".drl + ncdrill.log", "设计名含小数点可能改变输出文件名"),
        ("ipc2581_out", "ipc2581_out.exe", "IPC-2581 导出", ".brd + BOM/网络/叠层选项", "IPC-2581 XML + log", "选项决定内容完整度；不是所有查看器都解析扩展"),
        ("ipc356_out", "ipc356_out.exe", "IPC-356 测试网表", ".brd", ".ipc", "用于裸板测试，需核对网络/测试点"),
        ("pdf_out", "pdf_out.exe", "PDF 装配图", ".brd + 输出目录/层选项", "PDF + log", "检查位号、板框和层选择"),
        ("idx_out", "idx_out.exe", "IDX 机械交换", ".brd + 输出目录", ".idx", "结构/热设计交换；版本兼容需确认"),
        ("extracta", "extracta.exe", "逻辑视图 XML", ".brd", "XML 逻辑视图", "只读、免签出；适合解析网络/引脚"),
        ("techfile", "techfile.exe", "工艺/约束交换", ".brd", ".tcfx", "叠层/规则导出；导入前做差异审查"),
        ("dbstat", "dbstat.exe", "数据库版本/元信息", ".brd", "文本统计", "快速判断版本、架构与文件状态"),
        ("report", "report.exe", "报表", ".brd + 报表代码", "文本/CSV 报告", "报表代码与字段随版本变化"),
        ("brd2dml", "brd2dml.exe", "DML 导出", ".brd", ".dml", "为 Sigrity 准备模型；材料/叠层需先补齐"),
        ("step_out", "step_out.exe", "STEP 导出", ".brd", "STEP/STP", "3D 几何与器件高度需检查"),
        ("stream_out", "stream_out.exe", "数据流导出", "设计 + 格式配置", "目标格式文件", "按帮助确认支持的格式和选项"),
        ("netin/netrev", "netin.exe/netrev.exe", "网表导入/反向标注", "网表/ECO", "更新后的设计/反向标注文件", "先备份，检查 ECO 冲突"),
    ]
    for key, exe, name, inputs, outputs, note in mfg_features:
        add(_feature(mfg, exe, "制造/交换", name, f"把设计数据转换为 {name} 交付物或可读报告", inputs, outputs, note, cli=exe, modes="CLI", status="partial" if key not in {"artwork", "nctape", "ipc2581_out", "extracta", "dbstat", "report", "brd2dml", "dbdoctor"} else "verified", evidence="E-MFG-BASIC"))
    add(_feature(mfg, "ipc2581_in.exe", "制造/交换", "IPC-2581 导入", "把 IPC-2581 数据导入设计流程", "IPC-2581 XML", "导入结果/日志", "导入器对扩展和版本敏感", cli="ipc2581_in.exe", modes="CLI", status="partial"))
    add(_feature(mfg, "odbpp_in.exe", "制造/交换", "ODB++ 导入", "把 ODB++ 制造数据转为可设计对象", "ODB++ 目录/压缩包", "设计对象/日志", "层映射和网络恢复是重点", cli="odbpp_in.exe", modes="CLI", status="partial"))

    # Collaboration and 3D
    col = "EDM / Pulse / 3D / Migration"
    add(_feature(col, "EDMFlowManagerJRE.exe", "协作", "EDM/Pulse 项目管理", "管理工程、版本、流程和团队数据", "EDM/Pulse 服务、工程库", "项目/版本/流程状态", "依赖服务器、账号和数据库；本机功能需单独验证", "EDM Flow Manager", modes="GUI", status="partial"))
    add(_feature(col, "pcb3d.exe", "3D", "PCB 3D 查看/导出", "检查板级 3D 装配与高度冲突", ".brd + 3D 模型/高度信息", "3D 视图/STEP/报告", "器件模型缺失会导致装配不完整", "pcb3d / 3D Viewer", modes="GUI|CLI", status="partial"))
    add(_feature(col, "3DVU.exe", "3D", "3D Viewer", "查看 3D 装配和机械干涉", "3D 数据/模型", "可视化与检查结果", "模型单位/坐标系需统一", "3D Viewer", modes="GUI", status="indexed"))
    add(_feature(col, "DesignMigration.exe", "迁移", "设计迁移", "把其他 PCB 工具数据迁移到 Allegro 流程", "源设计/转换映射", "Allegro 设计/迁移报告", "迁移后必须重建约束、库和层映射", "Design Migration", modes="GUI", status="partial"))

    # Automation
    auto = "跨产品自动化"
    add(_feature(auto, "所有 GUI", "GUI", "产品选择自动化", "识别启动时的产品/许可证对话框并选择固定项", "窗口标题、产品列表、键盘/坐标", "已选择的会话", "Qt/MFC 控件树不一致；需要截图/UIA 兜底", modes="GUI", status="partial", evidence="E-GUI-CAPTURE-PRODUCT"))
    add(_feature(auto, "allegro.exe", "自动化", "SKILL 只读查询", "批量读取对象和 DRC，不触碰设计几何", "SKILL 脚本、已打开设计", "文本/JSON 报告", "errset 包裹单点失败，避免中断全批", "skill load/eval", skill="axl*", modes="GUI|SKILL", status="verified", evidence="E-PCB-SKILL"))
    add(_feature(auto, "allegro.exe", "自动化", "SKILL TCP 桥", "长期常驻 GUI，外部进程通过 TCP 发查询/写操作", "helper 可执行文件、端口、SKILL 表达式", "请求/响应、设计修改", "路径不能含空格；要加超时和清理测试对象", "ipcBeginProcess + TCP 127.0.0.1", skill="ipcBeginProcess", modes="SKILL|TCP", status="verified", evidence="E-PCB-BRIDGE"))
    add(_feature(auto, "所有 CLI", "自动化", "CLI 子进程", "无界面执行转换、报告和制造输出", "可执行文件、参数、工作目录、输入副本", "stdout/stderr、产物", "先查帮助；检查 exit code 与产物，不假设成功", modes="CLI", status="verified", evidence="E-CLI-MATRIX"))
    add(_feature(auto, "未来 MCP", "MCP", "能力发现/任务执行契约", "为 AI 代理暴露产品、能力、任务和错误模型", "能力目录、设计路径、任务参数", "结构化结果、artifact、task_id", "本文只定义契约，不实现服务器", modes="MCP", status="design-only", evidence="E-MCP-CONTRACT"))
    return rows


def menu_rows() -> list[dict]:
    menus = [
        ("Capture.exe", "File", "工程/设计/导入导出/打印"),
        ("Capture.exe", "Edit", "对象编辑、查找、属性"),
        ("Capture.exe", "View", "缩放、页、网格、工具栏"),
        ("Capture.exe", "Place", "器件、线、总线、层次块、端口"),
        ("Capture.exe", "Design", "设计规则、网表、注释、变体"),
        ("Capture.exe", "Tools", "ERC、脚本、CIS、交叉探测"),
        ("Capture.exe", "Reports", "BOM、DRC、工程报告"),
        ("Capture.exe", "Window/Help", "窗口与帮助"),
        ("pspice.exe", "File/Edit/View", "工程、模型、波形、视图"),
        ("pspice.exe", "PSpice", "仿真配置、运行、网表、高级分析"),
        ("pspice.exe", "Trace/Plot", "波形、测量、坐标轴"),
        ("pspice.exe", "Tools", "模型、元件库、选项"),
        ("allegro.exe", "File", "打开/保存/导入/导出/打印"),
        ("allegro.exe", "Edit", "移动、复制、删除、属性、撤销"),
        ("allegro.exe", "View", "缩放、层、颜色、3D、视图"),
        ("allegro.exe", "Add", "线、过孔、铜皮、文本、器件"),
        ("allegro.exe", "Display", "状态、层叠、DRC、测量"),
        ("allegro.exe", "Setup", "叠层、约束、焊盘、用户设置"),
        ("allegro.exe", "Place", "手动/自动放置、交换、对齐"),
        ("allegro.exe", "Route", "连接、扇出、推挤、滑动、差分、等长"),
        ("allegro.exe", "Shape", "铜皮、挖空、优先级、布尔"),
        ("allegro.exe", "Logic", "网表、网络、引脚、ECO"),
        ("allegro.exe", "Tools", "DRC、报告、脚本、数据库工具"),
        ("allegro.exe", "Manufacture", "Artwork、NC、测试点、DFM、IPC"),
        ("specctra.exe", "File", "DSN/RTE/SES/WIR 导入导出"),
        ("specctra.exe", "Setup", "规则、层、网格、策略"),
        ("specctra.exe", "AutoRoute", "Fanout、Route、Clean、后处理"),
        ("specctra.exe", "View/Report", "视图、状态、pass 报告"),
        ("apd.exe", "File/Edit/View", "封装工程、对象、3D 视图"),
        ("apd.exe", "Place", "Die、BGA、器件、叠层"),
        ("apd.exe", "Route", "Wirebond、Flip-chip、走线"),
        ("apd.exe", "Setup", "基板叠层、腔体、约束"),
        ("apd.exe", "Manufacture/Tools", "封装输出、DRC、DFM"),
        ("aurora.exe", "Workflow", "Design Setup、SI、PI、Thermal、Topology"),
        ("aurora.exe", "Setup", "材料、叠层、DC 网络、XNet、差分"),
        ("SystemSI.exe", "File/Edit/Simulate", "拓扑、模型、通道仿真、报告"),
        ("SystemPI.exe", "File/Edit/Simulate", "PDN、负载、阻抗、报告"),
        ("SystemTI.exe", "File/Edit/Simulate", "热模型、边界条件、温度结果"),
        ("TopWb.exe", "File/Edit/Topology", "拓扑、模型分配、预仿真"),
    ]
    return [
        {
            "menu_id": f"UI-{idx:03d}",
            "application": app,
            "top_menu": menu,
            "function_family": family,
            "capture_status": "manual-index",
            "evidence_id": "E-UI-INDEX",
        }
        for idx, (app, menu, family) in enumerate(menus, 1)
    ]


def automation_rows(features: list[dict]) -> list[dict]:
    rows = []
    for idx, f in enumerate(features, 1):
        if "CLI" not in f["automation_modes"] and "GUI" not in f["automation_modes"] and "SKILL" not in f["automation_modes"]:
            continue
        rows.append(
            {
                "automation_id": f"AUT-{idx:03d}",
                "feature_id": f["feature_id"],
                "product": f["product"],
                "application": f["application"],
                "feature": f["feature"],
                "route": f["automation_modes"],
                "blocking_semantics": "GUI 阻塞当前会话" if "GUI" in f["automation_modes"] else "子进程/请求阻塞",
                "recommended_wrapper": "MCP adapter -> GUI bridge / CLI subprocess",
                "evidence_id": f["evidence_id"],
            }
        )
    return rows


def command_family_rows(commands: list[dict]) -> list[dict]:
    groups: dict[str, list[str]] = {}
    for row in commands:
        name = row["command"]
        family = name.split("_")[0] if "_" in name else name[:1]
        groups.setdefault(family, []).append(name)
    return [
        {
            "family": family,
            "command_count": len(names),
            "sample_commands": "; ".join(names[:8]),
            "description_status": "family index only; see individual command rows",
        }
        for family, names in sorted(groups.items(), key=lambda item: (-len(item[1]), item[0]))
    ]


def apply_test_results(cli_data: list[dict], feature_data: list[dict]) -> None:
    sample_csv = EVIDENCE / "runs" / "cli-sample-summary.csv"
    help_csv = EVIDENCE / "runs" / "cli-help" / "summary.csv"
    if sample_csv.exists():
        rows = list(csv.DictReader(sample_csv.open(encoding="utf-8-sig")))
        status_by_tool = {r["tool"]: r for r in rows}
        for tool in cli_data:
            r = status_by_tool.get(tool["tool"])
            if r:
                tool["test_status"] = r["status"]
                tool["evidence_id"] = r["workdir"]
                tool["output_expectation"] = r.get("found", "") or tool["output_expectation"]
        for f in feature_data:
            tool = f["cli_entry"].split(";")[0].strip()
            if tool in status_by_tool:
                f["test_status"] = status_by_tool[tool]["status"]
                f["evidence_id"] = status_by_tool[tool]["workdir"]
    if help_csv.exists():
        rows = list(csv.DictReader(help_csv.open(encoding="utf-8-sig")))
        by_tool = {r["tool"]: r for r in rows}
        for tool in cli_data:
            if tool["test_status"] != "not-tested":
                continue
            r = by_tool.get(tool["tool"])
            if r:
                tool["test_status"] = "help-captured" if r["status"] == "help-captured" else r["status"]
                tool["evidence_id"] = "evidence/runs/cli-help/" + tool["tool"].replace(".", "_")


def main() -> None:
    CATALOG.mkdir(parents=True, exist_ok=True)
    product_data = products()
    app_data = application_rows()
    command_data = command_rows()
    skill_data = skill_rows()
    cli_data = cli_rows()
    format_data = file_format_rows()
    license_data = license_rows()
    source_data = source_rows()
    feature_data = feature_rows()
    for idx, row in enumerate(feature_data, 1):
        row["feature_id"] = f"FEAT-{idx:04d}"
    menu_data = menu_rows()
    automation_data = automation_rows(feature_data)
    apply_test_results(cli_data, feature_data)
    family_data = command_family_rows(command_data)
    runtime_data = [
        ("Capture.exe", "product-dialog-only", "13 entries; workspace unresponsive in one attempt", "2026-11-24"),
        ("allegro.exe", "partial", "product dialog + Start Page; design opening blocked by license service", "2026-11-24"),
        ("orcadx.exe", "product-dialog-only", "3 entries", "2026-11-24"),
        ("aurora.exe", "blocked", "No product licenses found", "2026-11-24"),
        ("apd.exe", "blocked", "No product licenses found", "2026-11-24"),
        ("SystemSI.exe", "product-dialog-only", "12 TopWb choices", "2026-11-24"),
        ("SystemPI.exe", "product-dialog-only", "4 TopWb choices", "2026-11-24"),
        ("SystemTI.exe", "product-dialog-only", "2 TopWb choices", "2026-11-24"),
        ("ModelEd.exe", "blocked", "PSpice Utility licensing error", "2026-11-24"),
        ("padstack_editor.exe", "verified-start", "MainWindow", "2026-11-24"),
        ("dbdoctor_ui.exe", "verified-start", "health monitor", "2026-11-24"),
        ("allegro_free_viewer.exe", "verified-start", "read-only window", "2026-11-24"),
        ("libcreator.exe", "partial", "Connection Error + workspace", "2026-11-24"),
        ("modelintegrity.exe", "verified-start", "workspace", "2026-11-24"),
        ("pcb3d.exe", "blocked", "no stable window; needs design/model", "2026-11-24"),
        ("3DVU.exe", "blocked", "system error dialog", "2026-11-24"),
        ("EDMFlowManagerJRE.exe", "blocked", "no interactive window; service/account needed", "2026-11-24"),
    ]

    write_csv(
        "products.csv",
        ["product_id", "product", "version", "install_root", "license_server", "status", "notes"],
        product_data,
    )
    write_csv(
        "applications.csv",
        ["app_id", "application", "relative_path", "size_bytes", "category", "purpose", "license_route", "documentation_status", "source"],
        app_data,
    )
    write_csv(
        "features.csv",
        ["feature_id", "product", "application", "module", "feature", "ui_path", "cli_entry", "skill_api", "purpose", "inputs", "outputs", "preconditions", "side_effects", "notes", "automation_modes", "test_status", "evidence_id"],
        feature_data,
    )
    write_csv(
        "commands.csv",
        ["command_id", "command", "aliases", "doc_target", "doc_kind", "ui_menu", "syntax_status", "source"],
        command_data,
    )
    write_csv(
        "skill-functions.csv",
        ["skill_function", "family", "source", "signature_status", "test_status", "evidence_id"],
        skill_data,
    )
    write_csv(
        "cli-tools.csv",
        ["tool", "batchhelp", "purpose", "usage_excerpt", "input_expectation", "output_expectation", "test_status", "evidence_id"],
        cli_data,
    )
    write_csv(
        "file-formats.csv",
        ["format_id", "extension", "purpose", "producer_consumer", "category", "canonical_example", "notes"],
        format_data,
    )
    write_csv(
        "licenses.csv",
        ["license_id", "product", "observed_choices", "highest_or_representative", "notes", "source"],
        license_data,
    )
    write_csv(
        "sources.csv",
        ["source_id", "kind", "title", "url_or_path", "accessed", "used_for", "snapshot", "notes"],
        source_data,
    )
    write_csv(
        "ui-menus.csv",
        ["menu_id", "application", "top_menu", "function_family", "capture_status", "evidence_id"],
        menu_data,
    )
    write_csv(
        "automation.csv",
        ["automation_id", "feature_id", "product", "application", "feature", "route", "blocking_semantics", "recommended_wrapper", "evidence_id"],
        automation_data,
    )
    write_csv(
        "command-families.csv",
        ["family", "command_count", "sample_commands", "description_status"],
        family_data,
    )
    write_csv(
        "runtime-status.csv",
        ["application", "status", "observed", "date"],
        [{"application": a, "status": s, "observed": o, "date": d} for a, s, o, d in runtime_data],
    )
    (CATALOG / "README.md").write_text(
        """# 机器目录

这些 CSV/JSON 是手册的单一事实源。Markdown 正文由 `tools/generate_manual.py` 从中生成，HTML 门户再读取 Markdown。

| 文件 | 说明 |
|---|---|
| `products.csv` | 安装产品组 |
| `applications.csv` | 397 个可执行组件 |
| `applications-enriched.csv` | 版本、产品名、公司 |
| `application-hashes.csv` | 代表性组件的 SHA-256 |
| `features.csv` | 103 个功能条目，含输入/输出/注意事项/状态 |
| `commands.csv` | 2094 条编辑器命令 |
| `command-families.csv` | 按前缀聚合的命令族 |
| `skill-functions.csv` | 1207 个 `axl*` 名称 |
| `cli-tools.csv` | 70 个 batchhelp 主题 |
| `ui-menus.csv` | 顶层菜单/功能族 |
| `file-formats.csv` | 文件格式 |
| `licenses.csv` | 观察到产品档位 |
| `runtime-status.csv` | 2026-11-24 GUI 复核状态 |
| `automation.csv` | 功能到 GUI/CLI/SKILL/MCP 路线 |
| `sources.csv` | 官网与本机来源 |
| `coverage.json` | 生成统计 |

## 重要口径

- `indexed` 仅表示已收录，不等于验证。
- `verified` 必须能定位到 `evidence/runs/` 或历史证据。
- `blocked` 必须保留原始错误。
- `skill-functions.csv` 只保证名称来自 PE 字符串，不保证签名。
""",
        encoding="utf-8",
    )
    coverage = {
        "generated": datetime.now().isoformat(timespec="seconds"),
        "install": str(INSTALL),
        "products": len(product_data),
        "applications": len(app_data),
        "features": len(feature_data),
        "commands": len(command_data),
        "skill_functions": len(skill_data),
        "cli_tools": len(cli_data),
        "formats": len(format_data),
        "licenses": len(license_data),
        "ui_menus": len(menu_data),
        "automation_entries": len(automation_data),
        "command_families": len(family_data),
        "runtime_status_entries": len(runtime_data),
        "sources": len(source_data),
        "application_hashes": sum(1 for _ in (CATALOG / "application-hashes.csv").open(encoding="utf-8-sig")) - 1 if (CATALOG / "application-hashes.csv").exists() else 0,
        "official_sources_checked": sum(1 for _ in (EVIDENCE / "sources" / "official-pages.csv").open(encoding="utf-8-sig")) - 1 if (EVIDENCE / "sources" / "official-pages.csv").exists() else 0,
        "notes": [
            "commands 来自 algcmdref.tgf；部分 tgf 目标为未落盘 FAQ。",
            "skill_functions 来自 allegro PE 字符串，只保证名称索引，不保证签名。",
            "test_status 由实测矩阵回填；indexed 不等于已验证。",
        ],
    }
    (CATALOG / "coverage.json").write_text(json.dumps(coverage, ensure_ascii=False, indent=2), encoding="utf-8")
    print("coverage.json written")


if __name__ == "__main__":
    main()
