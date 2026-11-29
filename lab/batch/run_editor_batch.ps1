param(
    [Parameter(Mandatory=$true)][string]$Boards,
    [string]$OutRoot = 'D:\cdx_batch\runs',
    [int]$TimeoutSec = 240,
    [string]$Exe = 'D:\software\Cadence\SPB_25.1\tools\bin\allegro.exe',
    [string]$UprevExe = 'D:\software\Cadence\SPB_25.1\tools\bin\allegro_uprev.exe',
    [switch]$Observe
)

# Batch-open boards in Allegro PCB Editor, run a SKILL probe, save the object counts.
# Each board gets its own work dir; dialogs are supervised by supervisor.ps1.

$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
. (Join-Path $here 'supervisor.ps1')
$policy = Read-Policy (Join-Path $here 'policy.json')

# accept a pipe-separated list so paths with spaces survive powershell -File
$boardList = @($Boards -split '\|' | Where-Object { $_ })

$staging = 'D:\cdx_batch'
$outDir = Join-Path $staging 'out'
New-Item -ItemType Directory -Force -Path $staging, $outDir, $OutRoot | Out-Null
Copy-Item (Join-Path $here 'probe.il') (Join-Path $staging 'probe.il') -Force

function Safe-Name([string]$s) {
    return ($s -replace '[^A-Za-z0-9_.-]', '_')
}

$results = @()
foreach ($board in $boardList) {
    if (-not (Test-Path -LiteralPath $board)) {
        $results += [pscustomobject]@{
            board = $board; status = 'missing'; seconds = 0; components = $null; nets = $null; drc = $null
        }
        continue
    }

    $name = Safe-Name ([IO.Path]::GetFileNameWithoutExtension($board))
    $runDir = Join-Path $OutRoot $name
    New-Item -ItemType Directory -Force -Path $runDir | Out-Null
    $design = Join-Path $runDir 'design.brd'
    Copy-Item -LiteralPath $board -Destination $design -Force

    $lock = "$design.lck"
    if (Test-Path -LiteralPath $lock) {
        $full = [IO.Path]::GetFullPath($lock)
        if ($full.StartsWith([IO.Path]::GetFullPath($runDir))) {
            Remove-Item -LiteralPath $lock -Force -ErrorAction SilentlyContinue
        }
    }

    $sentinelFs = Join-Path $outDir "$name.txt"
    if (Test-Path -LiteralPath $sentinelFs) { Remove-Item -LiteralPath $sentinelFs -Force -ErrorAction SilentlyContinue }
    $sentinelSkill = 'D:/cdx_batch/out/' + $name + '.txt'

    $scr = @(
        'skill load("D:/cdx_batch/probe.il")'
        ('skill cdxBatchProbe("{0}")' -f $sentinelSkill)
        'exit'
    ) -join "`r`n"
    Set-Content -LiteralPath (Join-Path $runDir 'run.scr') -Value $scr -Encoding ASCII

    # Old-format boards silently fall back to the Start Page in 25.1.
    # Up-rev a copy first; it is a headless dbdoctor wrapper and needs no GUI.
    $target = 'design.brd'
    $upreved = $false
    $uprevWarn = ''
    if (Test-Path -LiteralPath $UprevExe) {
        $upOut = Join-Path $runDir 'uprev.txt'
        $upErr = Join-Path $runDir 'uprev.err'
        $designUp = Join-Path $runDir 'design_up.brd'
        $up = Start-Process -FilePath $UprevExe -ArgumentList @('design.brd', 'design_up.brd') `
            -WorkingDirectory $runDir -PassThru -WindowStyle Hidden `
            -RedirectStandardOutput $upOut -RedirectStandardError $upErr
        $upOk = $up.WaitForExit(300000)
        if (-not $upOk) { try { $up.Kill() } catch {} }
        if ((Test-Path -LiteralPath $designUp) -and ((Get-Item -LiteralPath $designUp).Length -gt 0)) {
            $target = 'design_up.brd'
            $upreved = $true
        }
        if (Test-Path -LiteralPath $upOut) {
            $w = Select-String -LiteralPath $upOut -Pattern 'warnings?,.*errors? detected'
            if ($w) { $uprevWarn = $w[-1].Line.Trim() }
        }
    }

    $r = Invoke-SupervisedRun -Exe $Exe `
        -ArgList @($target, '-s', 'run.scr') `
        -WorkDir $runDir -RunDir $runDir -Policy $policy `
        -TimeoutSec $TimeoutSec -Sentinel $sentinelFs -Observe:$Observe

    $components = $null; $nets = $null; $drc = $null
    if (Test-Path -LiteralPath $sentinelFs) {
        foreach ($line in Get-Content -LiteralPath $sentinelFs) {
            if ($line -match '^components=(\d+)') { $components = [int]$matches[1] }
            if ($line -match '^nets=(\d+)') { $nets = [int]$matches[1] }
            if ($line -match '^drc=(\d+)') { $drc = [int]$matches[1] }
        }
    }

    $status = $r.status
    if ($r.sentinel -and $status -ne 'fatal_dialog') { $status = 'ok' }
    $loaded = ($components -ne $null -and $components -gt 0)
    if ($status -eq 'ok' -and -not $loaded) { $status = 'empty_design' }

    $results += [pscustomobject]@{
        board = [IO.Path]::GetFileName($board)
        status = $status
        loaded = $loaded
        upreved = $upreved
        uprev_warnings = $uprevWarn
        seconds = $r.elapsed_s
        components = $components
        nets = $nets
        drc = $drc
        dialogs = @($r.dialogs | ForEach-Object { $_.kind + ':' + $_.title })
    }
    Write-Host ("[{0}] {1}  {2}s  comps={3} nets={4} drc={5}  dialogs={6}" -f `
        $status, [IO.Path]::GetFileName($board), $r.elapsed_s, $components, $nets, $drc, $r.dialogs.Count)

    # keep going even when one board fails
    Start-Sleep -Milliseconds 300
}

$json = Join-Path $OutRoot 'results.json'
$results | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $json -Encoding UTF8
$csv = Join-Path $OutRoot 'summary.csv'
$results | Select-Object board, status, loaded, upreved, seconds, components, nets, drc |
    Export-Csv -NoTypeInformation -Encoding UTF8 -LiteralPath $csv

$results | Format-Table -AutoSize | Out-String -Width 200 | Write-Output
