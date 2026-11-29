param(
    [string]$Preset = "windows-x64"
)

$ErrorActionPreference = "Stop"
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $ac = Join-Path $PWD "build/$Preset/bin/ac.exe"
    if (-not (Test-Path $ac)) { $ac = Join-Path $PWD "build/$Preset/bin/Release/ac.exe" }
    if (-not (Test-Path $ac)) { throw "ac.exe not found; run tools\build.ps1 first" }

    & $ac doctor
    if ($LASTEXITCODE -ne 0) { throw "doctor failed" }

    $failed = 0
    Get-ChildItem workflows -Directory | ForEach-Object {
        $id = $_.Name
        & $ac workflow fmt $id --check
        if ($LASTEXITCODE -ne 0) { Write-Host "fmt check failed: $id"; $failed++ }
        & $ac workflow validate $id
        if ($LASTEXITCODE -ne 0) { Write-Host "validation failed: $id"; $failed++ }
    }
    if ($failed -gt 0) { throw "$failed workflow check(s) failed" }
    Write-Host "workflows validated"
}
finally {
    Pop-Location
}
