param(
    [string]$Configuration = "Debug",
    [switch]$Test
)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
& (Join-Path $root "native\CadenceAgent\build.ps1") -Configuration Release
dotnet build (Join-Path $root "CadenceAuto.slnx") -c $Configuration -v:minimal
$pluginA = Join-Path $root "src\CadenceAuto.Cli\bin\$Configuration\net10.0\runtimes\win-x64\native\plugins"
New-Item -ItemType Directory -Force -Path $pluginA | Out-Null
$runtimeRoots = @(
    (Join-Path $root "src\CadenceAuto.Core\bin\$Configuration\net10.0\runtimes"),
    (Join-Path $root "src\CadenceAuto.Cli\bin\$Configuration\net10.0\runtimes"),
    (Join-Path $root "tests\CadenceAuto.Core.Tests\bin\$Configuration\net10.0\runtimes")
)
foreach ($rt in $runtimeRoots) {
    if (-not (Test-Path -LiteralPath $rt)) { continue }
    foreach ($name in @("linux-arm64","linux-x64","osx-arm64","osx-x64","win-arm64")) {
        $candidate = Join-Path $rt $name
        if (Test-Path -LiteralPath $candidate) { Remove-Item -LiteralPath $candidate -Recurse -Force }
    }
}
if ($Test) { dotnet test (Join-Path $root "CadenceAuto.slnx") -c $Configuration -v:minimal --no-build }
