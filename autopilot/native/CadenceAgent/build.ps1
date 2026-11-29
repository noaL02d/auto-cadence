param(
    [string]$Configuration = "Release"
)

$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$vsRoot = "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools"
$vsDev = Join-Path $vsRoot "Common7\Tools\VsDevCmd.bat"
$cmake = Join-Path $vsRoot "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if (-not (Test-Path $vsDev)) { throw "VsDevCmd.bat not found: $vsDev" }
if (-not (Test-Path $cmake)) { throw "cmake.exe not found: $cmake" }
$build = Join-Path $here "build"
New-Item -ItemType Directory -Force -Path $build | Out-Null
$cmd = "`"$vsDev`" -arch=x64 -host_arch=x64 && `"$cmake`" -S `"$here`" -B `"$build`" -G `"Visual Studio 18 2026`" -A x64 && `"$cmake`" --build `"$build`" --config $Configuration"
cmd.exe /d /s /c $cmd
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$exe = Join-Path $build "$Configuration\CadenceAgent.exe"
if (-not (Test-Path $exe)) { throw "Build finished but executable is missing: $exe" }
$targets = @(
    (Join-Path $here "..\..\src\CadenceAuto.Cli\bin\Debug\net10.0\native"),
    (Join-Path $here "..\..\src\CadenceAuto.Cli\bin\Release\net10.0\native")
)
foreach ($dir in $targets) {
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    Copy-Item -LiteralPath $exe -Destination (Join-Path $dir "CadenceAgent.exe") -Force
}
Write-Output $exe
