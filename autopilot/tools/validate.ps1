param()
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
dotnet build (Join-Path $root "CadenceAuto.slnx") -v:minimal
dotnet test (Join-Path $root "CadenceAuto.slnx") --no-build -v:minimal
dotnet run --project (Join-Path $root "src\CadenceAuto.Cli") --no-build -- doctor
