"""Render cadence/RESULTS.json into a single self-contained REPORT.html."""

import base64
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RESULTS = ROOT / "RESULTS.json"
OUT = ROOT / "REPORT.html"

BADGE = {
    "verified": ("#123d1a", "#5fe08a", "VERIFIED"),
    "partial": ("#3d3212", "#ffd166", "PARTIAL"),
    "blocked": ("#3d1414", "#ff7b72", "BLOCKED"),
}


def embed(path: Path) -> str:
    if not path.exists():
        return ""
    b64 = base64.b64encode(path.read_bytes()).decode()
    return f'<img src="data:image/png;base64,{b64}" alt="{path.name}">'


def main() -> None:
    data = json.loads(RESULTS.read_text(encoding="utf-8"))
    cases = data["cases"]
    counts = {k: sum(1 for c in cases if c["status"] == k) for k in BADGE}

    rows = []
    pics = []
    for c in cases:
        bg, fg, label = BADGE.get(c["status"], ("#222", "#ccc", c["status"]))
        ev = "<br>".join(
            f'<a href="{e}">{e}</a>' for e in c.get("evidence", [])
        )
        rows.append(
            "<tr>"
            f'<td class="mono">{c["id"]}</td>'
            f'<td>{c["product"]}</td>'
            f'<td>{c["route"]}</td>'
            f'<td>{c["title"]}</td>'
            f'<td><span class="badge" style="background:{bg};color:{fg}">{label}</span></td>'
            f'<td class="detail">{c.get("detail", "")}</td>'
            f'<td class="mono small">{ev}</td>'
            "</tr>"
        )
        for e in c.get("evidence", []):
            if e.lower().endswith(".png"):
                html = embed(ROOT / e)
                if html:
                    pics.append(f'<figure><figcaption>{c["id"]} · {c["title"]} · {e}</figcaption>{html}</figure>')

    doc = f"""<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8">
<title>Cadence SPB 25.1 接口实测报告</title>
<style>
:root {{ color-scheme: dark; }}
body {{ margin:0; padding:32px 40px; background:#12151a; color:#e6e6e6;
  font:14px/1.6 "Segoe UI","Microsoft YaHei",sans-serif; }}
h1 {{ font-size:24px; margin:0 0 4px; }}
h2 {{ font-size:17px; margin:32px 0 10px; border-left:3px solid #4c9aff; padding-left:10px; }}
.sub {{ color:#8b949e; margin-bottom:20px; }}
.cards {{ display:flex; gap:14px; flex-wrap:wrap; margin:18px 0 6px; }}
.card {{ background:#1b2027; border:1px solid #232a33; border-radius:10px; padding:12px 18px; min-width:120px; }}
.card b {{ display:block; font-size:22px; }}
table {{ width:100%; border-collapse:collapse; margin-top:8px; font-size:13px; }}
th,td {{ border-bottom:1px solid #232a33; padding:8px 10px; vertical-align:top; text-align:left; }}
th {{ color:#8b949e; font-weight:600; background:#171b21; }}
.mono {{ font-family:Consolas,monospace; }}
.small {{ font-size:11px; word-break:break-all; }}
.detail {{ color:#c9d1d9; max-width:520px; }}
.badge {{ padding:2px 8px; border-radius:99px; font-size:11px; font-weight:700; letter-spacing:.04em; }}
figure {{ margin:22px 0; background:#1b2027; border:1px solid #232a33; border-radius:10px; padding:12px; }}
figure img {{ width:100%; border-radius:6px; display:block; }}
figcaption {{ color:#8b949e; font-size:12px; margin-bottom:8px; }}
code {{ background:#1b2027; padding:1px 5px; border-radius:4px; }}
footer {{ margin-top:36px; color:#6e7681; font-size:12px; }}
</style></head><body>
<h1>Cadence SPB 25.1 接口实测报告</h1>
<div class="sub">生成日期 {data["generated"]} · 安装根 <code>{data["install_root"]}</code> ·
文件版本 {data["file_version"]} · GUI 版本 {data["gui_version"]} ·
license <code>{data["license_env"]["CDS_LIC_FILE"]}</code></div>

<div class="cards">
  <div class="card"><span>用例总数</span><b>{len(cases)}</b></div>
  <div class="card"><span style="color:#5fe08a">已验证</span><b>{counts["verified"]}</b></div>
  <div class="card"><span style="color:#ffd166">部分</span><b>{counts["partial"]}</b></div>
  <div class="card"><span style="color:#ff7b72">受阻</span><b>{counts["blocked"]}</b></div>
</div>

<h2>结论</h2>
<p>1. <b>无界面批处理被 license 挡住</b>，但 GUI 会话、SKILL 脚本、以及 <code>ipc2581_out / extracta / artwork / nctape</code>
四个制造与格式转换 CLI 都能实际跑通，且后者不必签出 license。</p>
<p>2. <b>SKILL 是 25.1 最稳的自动化入口</b>：PCB Editor 与 APD 都能用同一份探针读取器件、网络、DRC；
注意 <code>fprintf</code> 必须用 <code>%L</code>，用 <code>%s</code> 会因返回值为 list 而中断。</p>
<p>3. <b>启动器本身就是 license 选择器</b>：APD 有 4 个产品选项，Aurora 有 2 个（含 2 个 token），
这决定了同一份可执行文件能以哪种授权能力运行。</p>
<p>4. <b>apd.exe / aurora.exe 只是壳</b>：PE 导入表仅 43 项，真正引擎在 190 MB 的 allegro.exe 里，
其中含 976 个 <code>axl*</code> 符号与 SIP/PA 系列 feature 字符串。</p>

<h2>用例明细</h2>
<table>
<thead><tr><th>ID</th><th>产品</th><th>路线</th><th>用例</th><th>状态</th><th>说明</th><th>证据</th></tr></thead>
<tbody>{"".join(rows)}</tbody></table>

<h2>截图证据</h2>
{"".join(pics) if pics else "<p>无截图。</p>"}

<footer>本报告由 _shared/scripts/make_report.py 依据 RESULTS.json 生成，可重复执行。所有测试均在合法授权的本机环境中进行，
未修改任何 license 文件或校验逻辑。</footer>
</body></html>
"""
    OUT.write_text(doc, encoding="utf-8")
    print(f"wrote {OUT} ({OUT.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
