param(
    [string]$Root = (Split-Path $PSScriptRoot -Parent)
)

$ErrorActionPreference = 'Stop'
$manifest = @()
$mdFiles = @(
    Get-ChildItem -LiteralPath (Join-Path $Root 'manual') -Recurse -File -Filter *.md
    Get-ChildItem -LiteralPath (Join-Path $Root 'evidence') -File -Filter *.md
    Get-ChildItem -LiteralPath (Join-Path $Root 'evidence\sources') -File -Filter *.md -ErrorAction SilentlyContinue
    Get-ChildItem -LiteralPath (Join-Path $Root 'autopilot') -File -Filter *.md -ErrorAction SilentlyContinue
    Get-ChildItem -LiteralPath (Join-Path $Root 'autopilot\docs') -File -Filter *.md -ErrorAction SilentlyContinue
    Get-ChildItem -LiteralPath (Join-Path $Root 'autopilot\evidence') -Recurse -File -Filter *.md -ErrorAction SilentlyContinue
)
$manifestPath = Join-Path $Root 'catalog\site-manifest.json'

foreach ($file in $mdFiles) {
    $rel = [IO.Path]::GetRelativePath($Root, $file.FullName).Replace('\','/')
    $text = Get-Content -LiteralPath $file.FullName -Raw
    $title = if ($text -match '(?m)^#\s+(.+)$') { $matches[1].Trim() } else { $file.BaseName }
    $group = if ($rel -like 'manual/*') { ($rel -split '/')[1] } elseif ($rel -like 'evidence/*') { 'evidence' } elseif ($rel -like 'autopilot/*') { 'autopilot' } else { 'other' }
    $htmlRel = $rel -replace '\.md$','.html'
    $plain = $text -replace '(?m)^#+\s*','' -replace '\[([^\]]+)\]\([^)]+\)','$1' -replace '[`|>*_#-]',' ' -replace '\s+',' '
    if ($plain.Length -gt 5000) { $plain = $plain.Substring(0,5000) }
    $manifest += [pscustomobject]@{
        path = $rel
        html = $htmlRel
        title = $title
        group = $group
        content = $plain.Trim()
    }

    $rendered = ConvertFrom-Markdown -Path $file.FullName
    $body = $rendered.Html
    $body = $body -replace 'href="([^"]+)\.md(#[^"]*)?"', 'href="$1.html$2"'
    $depth = ($rel -split '/').Count - 1
    $up = ('../' * $depth)
    $nav = @"
<div class="topbar">
  <a href="${up}index.html">Cadence 手册</a>
  <a href="${up}manual/00_overview/README.html">总览</a>
  <a href="${up}catalog/features.csv">功能目录</a>
  <a href="${up}evidence/results.csv">实测矩阵</a>
</div>
"@
    $page = @"
<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>$title</title>
<style>
:root{--bg:#0f1115;--panel:#171a21;--text:#e6e8ec;--muted:#9ca3af;--accent:#7cc4ff;--line:#2a2f3a}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:15px/1.75 "Microsoft YaHei","Segoe UI",sans-serif}
.topbar{position:sticky;top:0;z-index:5;display:flex;gap:18px;padding:12px 24px;background:#0f1115ee;border-bottom:1px solid var(--line);backdrop-filter:blur(8px)}
.topbar a{color:var(--accent);text-decoration:none}.topbar a:hover{text-decoration:underline}
main{max-width:1080px;margin:0 auto;padding:28px 28px 80px}
h1{font-size:2rem;line-height:1.25;margin-top:.4rem}h2{margin-top:2rem;border-bottom:1px solid var(--line);padding-bottom:.35rem}
a{color:var(--accent)}code{background:#202634;padding:.12em .32em;border-radius:4px}
pre{background:#11151d;border:1px solid var(--line);padding:14px;overflow:auto;border-radius:8px}
table{border-collapse:collapse;width:100%;margin:16px 0;display:block;overflow:auto}th,td{border:1px solid var(--line);padding:7px 9px;vertical-align:top}
th{background:#1e2430;text-align:left}blockquote{border-left:4px solid var(--accent);margin:16px 0;padding:4px 16px;color:var(--muted);background:#151922}
img{max-width:100%;height:auto}
.mermaid{overflow:auto;margin:16px 0;padding:12px;background:#11151d;border:1px solid var(--line);border-radius:8px}
</style>
</head>
<body>$nav<main>$body</main>
<script type="module">
try {
  const mermaid = (await import("https://cdn.jsdelivr.net/npm/mermaid@11/dist/mermaid.esm.min.mjs")).default;
  const codeBlocks = Array.from(document.querySelectorAll("pre code.language-mermaid"));
  codeBlocks.forEach((code) => {
    const host = document.createElement("div");
    host.className = "mermaid";
    host.textContent = code.textContent;
    code.parentElement.replaceWith(host);
  });
  mermaid.initialize({ startOnLoad: false, theme: "dark" });
  await mermaid.run({ nodes: Array.from(document.querySelectorAll(".mermaid")) });
} catch (error) {
  console.warn("Mermaid unavailable; showing source blocks.", error);
}
</script>
</body>
</html>
"@
    $out = Join-Path $Root $htmlRel
    New-Item -ItemType Directory -Force -Path (Split-Path $out) | Out-Null
    Set-Content -LiteralPath $out -Value $page -Encoding UTF8
}

$manifest | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $manifestPath -Encoding UTF8

$groups = $manifest | Group-Object group | Sort-Object Name
$cards = foreach ($g in $groups) {
    $first = $g.Group | Where-Object { $_.path -match '/README\.md$' } | Select-Object -First 1
    if (-not $first) { $first = $g.Group | Sort-Object path | Select-Object -First 1 }
    $ordered = @($g.Group | Where-Object { $_.path -match '/README\.md$' }) + @($g.Group | Where-Object { $_.path -notmatch '/README\.md$' } | Sort-Object path)
    $items = ($ordered | ForEach-Object {
        $searchText = [System.Net.WebUtility]::HtmlEncode((($_.title + ' ' + $_.content) -replace '\s+',' '))
        "<li data-search=""$searchText""><a href=""$($_.html)"">$($_.title)</a></li>"
    }) -join "`n"
    $name = switch ($g.Name) {
        '00_overview' {'00 总览'}
        '01_capture' {'01 Capture'}
        '02_pspice' {'02 PSpice'}
        '03_pcb-editor' {'03 PCB Editor'}
        '04_router' {'04 Router'}
        '05_packaging' {'05 APD / SiP'}
        '06_sigrity' {'06 Sigrity'}
        '07_library-and-data' {'07 库与数据'}
        '08_manufacturing-exchange' {'08 制造与交换'}
        '09_collaboration-3d' {'09 协作 / 3D'}
        '10_automation' {'10 自动化'}
        'evidence' {'证据与实测'}
        'autopilot' {'Cadence Autopilot'}
        default {$g.Name}
    }
    "<section class=""card""><h2><a href=""$($first.html)"">$name</a></h2><ul>$items</ul></section>"
}

$search = $manifest | Select-Object title,html,group,content | ConvertTo-Json -Depth 3
$index = @"
<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Cadence SPB 25.1 全家桶手册</title>
<style>
:root{--bg:#0f1115;--panel:#171a21;--text:#e6e8ec;--muted:#9ca3af;--accent:#7cc4ff;--line:#2a2f3a}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:15px/1.65 "Microsoft YaHei","Segoe UI",sans-serif}
header{padding:48px 28px 28px;max-width:1180px;margin:auto}h1{font-size:2.4rem;margin:0 0 10px}header p{color:var(--muted);max-width:900px}
.search{width:min(760px,100%);padding:13px 16px;border-radius:10px;border:1px solid var(--line);background:#11151d;color:var(--text);font-size:16px;margin-top:16px}
main{max-width:1180px;margin:auto;padding:0 28px 80px;display:grid;grid-template-columns:repeat(auto-fit,minmax(300px,1fr));gap:16px}
.card{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:8px 18px 16px}.card h2{font-size:1.12rem;margin:10px 0}.card h2 a{color:var(--accent);text-decoration:none}
.card ul{margin:0;padding-left:18px}.card li{margin:4px 0}.card a{color:var(--text);text-decoration:none}.card a:hover{color:var(--accent)}
.meta{display:flex;gap:18px;flex-wrap:wrap;color:var(--muted);font-size:13px;margin-top:16px}.meta a{color:var(--accent)}
#empty{display:none;color:var(--muted);grid-column:1/-1}
</style>
</head>
<body>
<header>
<h1>Cadence SPB 25.1 全家桶手册</h1>
<p>面向 AI 批量调用 GUI/CLI/SKILL/MCP 的功能、输入输出、注意事项与实测证据。覆盖本机 <code>Cadence OrCAD X and Allegro X 25.1</code>，不含未安装的 IC 设计产品。</p>
<input id="q" class="search" placeholder="搜索软件、功能、命令、文件格式或注意事项…">
<div class="meta">
<span>397 个应用组件</span><span>103 个功能条目</span><span>2094 条命令</span><span>1207 个 axl* 名称</span><span>70 个 CLI 主题</span>
<a href="README.html">README</a><a href="catalog/features.csv">features.csv</a><a href="evidence/results.csv">results.csv</a>
</div>
</header>
<main id="cards">
$($cards -join "`n")
<div id="empty">没有匹配项。</div>
</main>
<script>
const items=$search;
const q=document.getElementById('q');
q.addEventListener('input',()=>{
  const v=q.value.toLowerCase().trim();
  document.querySelectorAll('.card').forEach(c=>{
    let shown=false;
    c.querySelectorAll('li').forEach(li=>{
      const hay=(li.dataset.search||'').toLowerCase();
      const ok=!v||hay.includes(v);
      li.style.display=ok?'':'none'; shown=shown||ok;
    });
    c.style.display=shown?'':'none';
  });
  document.getElementById('empty').style.display=[...document.querySelectorAll('.card')].some(c=>c.style.display!=='none')?'none':'block';
});
</script>
</body>
</html>
"@
Set-Content -LiteralPath (Join-Path $Root 'index.html') -Value $index -Encoding UTF8

$readmePath = Join-Path $Root 'README.md'
if (Test-Path -LiteralPath $readmePath) {
    $rendered = ConvertFrom-Markdown -Path $readmePath
    $body = $rendered.Html -replace 'href="([^"]+)\.md(#[^"]*)?"', 'href="$1.html$2"'
    $readmeHtml = @"
<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Cadence SPB 25.1 全家桶手册 README</title>
<style>
:root{--bg:#0f1115;--panel:#171a21;--text:#e6e8ec;--muted:#9ca3af;--accent:#7cc4ff;--line:#2a2f3a}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:15px/1.75 "Microsoft YaHei","Segoe UI",sans-serif}
.topbar{position:sticky;top:0;display:flex;gap:18px;padding:12px 24px;background:#0f1115ee;border-bottom:1px solid var(--line)}
.topbar a{color:var(--accent);text-decoration:none}main{max-width:1080px;margin:auto;padding:28px 28px 80px}
h1{font-size:2rem}h2{margin-top:2rem;border-bottom:1px solid var(--line);padding-bottom:.35rem}a{color:var(--accent)}
code{background:#202634;padding:.12em .32em;border-radius:4px}pre{background:#11151d;border:1px solid var(--line);padding:14px;overflow:auto;border-radius:8px}
table{border-collapse:collapse;width:100%;margin:16px 0;display:block;overflow:auto}th,td{border:1px solid var(--line);padding:7px 9px;vertical-align:top}th{background:#1e2430;text-align:left}
.mermaid{overflow:auto;margin:16px 0;padding:12px;background:#11151d;border:1px solid var(--line);border-radius:8px}
</style></head><body><div class="topbar"><a href="index.html">门户</a><a href="manual/00_overview/README.html">总览</a><a href="manual/10_automation/README.html">自动化</a></div><main>$body</main>
<script type="module">
try {
  const mermaid = (await import("https://cdn.jsdelivr.net/npm/mermaid@11/dist/mermaid.esm.min.mjs")).default;
  const codeBlocks = Array.from(document.querySelectorAll("pre code.language-mermaid"));
  codeBlocks.forEach((code) => {
    const host = document.createElement("div");
    host.className = "mermaid";
    host.textContent = code.textContent;
    code.parentElement.replaceWith(host);
  });
  mermaid.initialize({ startOnLoad: false, theme: "dark" });
  await mermaid.run({ nodes: Array.from(document.querySelectorAll(".mermaid")) });
} catch (error) {
  console.warn("Mermaid unavailable; showing source blocks.", error);
}
</script>
</body></html>
"@
    Set-Content -LiteralPath (Join-Path $Root 'README.html') -Value $readmeHtml -Encoding UTF8
}
Write-Output "Generated $($manifest.Count) HTML pages and index.html"
