param(
    [Parameter(Mandatory=$true)][string]$Designs,
    [string]$OutRoot = 'D:\cdx_batch\router_runs',
    [int]$TimeoutSec = 300,
    [string]$Exe = 'D:\software\Cadence\SPB_25.1\tools\bin\32bit\specctra.exe',
    [string]$DoFile = 'trace.do',
    [switch]$Observe
)

# Batch autoroute with Allegro PCB Router (specctra.exe).
# Input is a pipe-separated list of .dsn files.

$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
. (Join-Path $here 'supervisor.ps1')
$policy = Read-Policy (Join-Path $here 'policy.json')

$designList = @($Designs -split '\|' | Where-Object { $_ })
New-Item -ItemType Directory -Force -Path $OutRoot | Out-Null

function Safe-Name([string]$s) { return ($s -replace '[^A-Za-z0-9_.-]', '_') }

$results = @()
foreach ($dsn in $designList) {
    if (-not (Test-Path -LiteralPath $dsn)) {
        $results += [pscustomobject]@{ design = $dsn; status = 'missing' }
        continue
    }
    $name = Safe-Name ([IO.Path]::GetFileNameWithoutExtension($dsn))
    $runDir = Join-Path $OutRoot $name
    New-Item -ItemType Directory -Force -Path $runDir | Out-Null
    Copy-Item -LiteralPath $dsn -Destination (Join-Path $runDir 'design.dsn') -Force
    Copy-Item -LiteralPath (Join-Path $here $DoFile) -Destination (Join-Path $runDir $DoFile) -Force

    $sentinel = Join-Path $runDir 'trace_final.sts'
    if (Test-Path -LiteralPath $sentinel) { Remove-Item -LiteralPath $sentinel -Force -ErrorAction SilentlyContinue }

    $r = Invoke-SupervisedRun -Exe $Exe `
        -ArgList @('design.dsn', '-do', $DoFile, '-quit', '-s', 'trace_monitor.sts') `
        -WorkDir $runDir -RunDir $runDir -Policy $policy `
        -TimeoutSec $TimeoutSec -Sentinel $sentinel -Observe:$Observe

    $completion = $null; $unconn = $null; $vias = $null
    $sts = Join-Path $runDir 'trace_final.sts'
    if (Test-Path -LiteralPath $sts) {
        $txt = Get-Content -Raw -LiteralPath $sts
        if ($txt -match 'Completion\s*=\s*([\d.]+)%') { $completion = [double]$matches[1] }
        if ($txt -match 'Unconnections\s*=\s*(\d+)') { $unconn = [int]$matches[1] }
        if ($txt -match 'Total Vias=(\d+)') { $vias = [int]$matches[1] }
    }
    if ($null -eq $completion) {
        $mon = Join-Path $runDir 'trace_monitor.sts'
        if (Test-Path -LiteralPath $mon) {
            $txt2 = Get-Content -Raw -LiteralPath $mon
            if ($txt2 -match 'Completion\s*=\s*([\d.]+)%') { $completion = [double]$matches[1] }
            if ($txt2 -match 'Unconnections\s*=\s*(\d+)') { $unconn = [int]$matches[1] }
        }
    }

    $status = $r.status
    if ($r.sentinel) { $status = 'ok' }
    if ($status -eq 'ok' -and $null -eq $completion) { $status = 'no_status_file' }

    $results += [pscustomobject]@{
        design = [IO.Path]::GetFileName($dsn)
        status = $status
        seconds = $r.elapsed_s
        completion = $completion
        unconnected = $unconn
        vias = $vias
        dialogs = @($r.dialogs | ForEach-Object { $_.kind })
    }
    Write-Host ("[{0}] {1}  {2}s  completion={3}  unconn={4}  vias={5}" -f `
        $status, [IO.Path]::GetFileName($dsn), $r.elapsed_s, $completion, $unconn, $vias)
    Start-Sleep -Milliseconds 300
}

$results | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $OutRoot 'results.json') -Encoding UTF8
$results | Export-Csv -NoTypeInformation -Encoding UTF8 -LiteralPath (Join-Path $OutRoot 'summary.csv')
$results | Format-Table -AutoSize | Out-String -Width 200 | Write-Output
