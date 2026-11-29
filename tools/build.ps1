param(
    [string]$Preset = "windows-x64",
    [switch]$Test
)

$ErrorActionPreference = "Stop"
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    cmake --preset $Preset
    cmake --build --preset $Preset
    if ($Test) {
        ctest --preset $Preset
    }
    Write-Host "built: build/$Preset/bin/ac.exe (or bin/Release/ac.exe for Visual Studio)"
}
finally {
    Pop-Location
}
