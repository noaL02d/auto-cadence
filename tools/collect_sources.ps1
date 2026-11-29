param([string]$Root = (Split-Path $PSScriptRoot -Parent))

$ErrorActionPreference = 'Continue'
$sources = Import-Csv (Join-Path $Root 'catalog\sources.csv')
$outDir = Join-Path $Root 'evidence\sources'
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$rows = @()
foreach ($s in $sources) {
    if ($s.kind -ne 'official') { continue }
    $tmp = Join-Path $env:TEMP ('cadence-source-' + [guid]::NewGuid().ToString('N') + '.html')
    curl.exe -L -A "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 Chrome/130 Safari/537.36" -s -o $tmp -w "%{http_code}" $s.url_or_path | Out-Null
    $status = if (Test-Path $tmp) { (Get-Item $tmp).Length } else { 0 }
    $html = if (Test-Path $tmp) { Get-Content -LiteralPath $tmp -Raw } else { '' }
    $title = if ($html -match '(?s)<title>(.*?)</title>') { [System.Net.WebUtility]::HtmlDecode(($matches[1] -replace '\s+',' ').Trim()) } else { '' }
    $desc = if ($html -match '(?s)<meta name="description" content="([^"]*)"') { [System.Net.WebUtility]::HtmlDecode($matches[1]) } else { '' }
    $hash = if (Test-Path $tmp) { (Get-FileHash -LiteralPath $tmp -Algorithm SHA256).Hash } else { '' }
    $rows += [pscustomobject]@{
        source_id = $s.source_id
        title = $s.title
        url = $s.url_or_path
        accessed = '2026-11-24'
        http_body_bytes = $status
        page_title = $title
        meta_description = $desc
        sha256 = $hash
        note = '公开页面；仅保存元数据/摘要，不镜像整站。'
    }
    Remove-Item -LiteralPath $tmp -ErrorAction SilentlyContinue
}
$rows | Export-Csv -NoTypeInformation -Encoding UTF8 (Join-Path $outDir 'official-pages.csv')
$rows | Format-Table -AutoSize | Out-String -Width 200 | Write-Output
