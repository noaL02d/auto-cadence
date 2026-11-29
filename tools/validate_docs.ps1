param([string]$Root = (Split-Path $PSScriptRoot -Parent))

$errors = @()
$files = @(Get-ChildItem -LiteralPath $Root -Recurse -File -Filter *.md |
    Where-Object { $_.FullName -notmatch '\\evidence\\legacy\\' })
foreach ($file in $files) {
    $text = Get-Content -LiteralPath $file.FullName -Raw
    $matches = [regex]::Matches($text, '\[[^\]]+\]\(([^)]+)\)')
    foreach ($m in $matches) {
        $target = $m.Groups[1].Value.Trim()
        if ($target -match '^(https?://|mailto:|#)') { continue }
        $target = ($target -split '#')[0]
        if ([string]::IsNullOrWhiteSpace($target)) { continue }
        $target = [uri]::UnescapeDataString($target)
        $resolved = [IO.Path]::GetFullPath((Join-Path $file.DirectoryName $target))
        if (-not (Test-Path -LiteralPath $resolved)) {
            $errors += "$($file.FullName): missing -> $target"
        }
    }
}
if ($errors.Count -gt 0) {
    $errors | Set-Content -LiteralPath (Join-Path $Root 'evidence\link-errors.txt') -Encoding UTF8
    $errors | Write-Output
    exit 1
}

$htmlFiles = @(Get-ChildItem -LiteralPath $Root -Recurse -File -Filter *.html |
    Where-Object { $_.FullName -notmatch '\\evidence\\legacy\\' })
foreach ($file in $htmlFiles) {
    $text = Get-Content -LiteralPath $file.FullName -Raw
    $matches = [regex]::Matches($text, '(?:href|src)="([^"]+)"')
    foreach ($m in $matches) {
        $target = $m.Groups[1].Value.Trim()
        if ($target -match '^(https?://|mailto:|#|javascript:)') { continue }
        $target = ($target -split '#')[0]
        if ([string]::IsNullOrWhiteSpace($target)) { continue }
        $target = [uri]::UnescapeDataString($target)
        $resolved = [IO.Path]::GetFullPath((Join-Path $file.DirectoryName $target))
        if (-not (Test-Path -LiteralPath $resolved)) {
            $errors += "$($file.FullName): missing HTML target -> $target"
        }
    }
}
if ($errors.Count -gt 0) {
    $errors | Set-Content -LiteralPath (Join-Path $Root 'evidence\link-errors.txt') -Encoding UTF8
    $errors | Write-Output
    exit 1
}
Remove-Item -LiteralPath (Join-Path $Root 'evidence\link-errors.txt') -ErrorAction SilentlyContinue
Write-Output "OK: all local Markdown/HTML links resolve ($($files.Count) md, $($htmlFiles.Count) html)"
