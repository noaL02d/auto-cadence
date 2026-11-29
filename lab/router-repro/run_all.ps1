param(
    [ValidateSet('sweep', 'micro', 'all')]
    [string]$Mode = 'all',
    [int]$Runs = 3,
    [string]$OutDir = (Join-Path $PSScriptRoot 'out'),
    [switch]$NoGui
)

# One-command reproduction for the Cadence router study.
#   .\run_all.ps1 -Mode all
#   .\run_all.ps1 -Mode micro -Runs 1
# -NoGui is reserved: specctra still needs its product-selection window.

$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
$install = 'D:\software\Cadence\SPB_25.1'
$exe = Join-Path $install 'tools\bin\32bit\specctra.exe'
$lesson = Join-Path $install 'share\specctra\tutorial\lesson1.dsn'
$python = 'D:\software\Python\Python314\python.exe'
if (-not (Test-Path -LiteralPath $python)) { $python = 'python' }

. (Join-Path $here '..\batch\supervisor.ps1')
$policy = Read-Policy (Join-Path $here '..\batch\policy.json')
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

function Invoke-RouterRun {
    param(
        [string]$DesignPath,
        [string]$DoText,
        [string]$RunDir,
        [hashtable]$Meta
    )

    New-Item -ItemType Directory -Force -Path $RunDir | Out-Null
    Copy-Item -LiteralPath $DesignPath -Destination (Join-Path $RunDir 'design.dsn') -Force
    Set-Content -LiteralPath (Join-Path $RunDir 'config.do') -Value $DoText -Encoding ASCII

    $sid = 'bw_' + [guid]::NewGuid().ToString('N')
    $fsw = New-Object System.IO.FileSystemWatcher
    $fsw.Path = $RunDir
    $fsw.Filter = 'best.wir'
    $fsw.NotifyFilter = [System.IO.NotifyFilters]'FileName, LastWrite, Size'
    $fsw.EnableRaisingEvents = $true
    Register-ObjectEvent -InputObject $fsw -EventName Changed -SourceIdentifier $sid | Out-Null

    $sentinel = Join-Path $RunDir 'final.sts'
    Remove-Item -LiteralPath $sentinel -Force -ErrorAction SilentlyContinue
    $r = Invoke-SupervisedRun -Exe $exe `
        -ArgList @('design.dsn', '-do', 'config.do', '-quit', '-s', 'monitor.sts') `
        -WorkDir $RunDir -RunDir $RunDir -Policy $policy `
        -TimeoutSec 120 -Sentinel $sentinel

    $writes = @(Get-Event | Where-Object { $_.SourceIdentifier -eq $sid }).Count
    Unregister-Event -SourceIdentifier $sid -ErrorAction SilentlyContinue
    Remove-Event -SourceIdentifier $sid -ErrorAction SilentlyContinue
    $fsw.EnableRaisingEvents = $false
    $fsw.Dispose()

    $rte = Join-Path $RunDir 'final.rte'
    $hash = ''
    if (Test-Path -LiteralPath $rte) {
        $hash = (Get-FileHash -LiteralPath $rte -Algorithm SHA256).Hash
    }

    $Meta['status'] = $r.status
    $Meta['bestwir_writes'] = $writes
    $Meta['rte_sha256'] = $hash
    $Meta | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $RunDir 'meta.json') -Encoding UTF8

    [pscustomobject]@{
        dir = $RunDir
        status = $r.status
        seconds = $r.elapsed_s
        writes = $writes
        hash = $hash
    }
}

$sweepConfigs = @(
    @{ name = 'route05';  route = 5;   second = $null; clean = 2; repeats = 1 },
    @{ name = 'route10';  route = 10;  second = $null; clean = 2; repeats = 1 },
    @{ name = 'route25';  route = 25;  second = $null; clean = 2; repeats = $Runs },
    @{ name = 'route50';  route = 50;  second = $null; clean = 2; repeats = 1 },
    @{ name = 'route100'; route = 100; second = $null; clean = 2; repeats = 1 },
    @{ name = 'clean1';   route = 25;  second = $null; clean = 1; repeats = 1 },
    @{ name = 'clean4';   route = 25;  second = $null; clean = 4; repeats = 1 },
    @{ name = 'clean8';   route = 25;  second = $null; clean = 8; repeats = 1 },
    @{ name = 'r25m1';    route = 25;  second = 1;     clean = 2; repeats = 1 },
    @{ name = 'r25m4';    route = 25;  second = 4;     clean = 2; repeats = 1 },
    @{ name = 'r25m16';   route = 25;  second = 16;    clean = 2; repeats = 1 },
    @{ name = 'r25m64';   route = 25;  second = 64;    clean = 2; repeats = 1 }
)

if ($Mode -in @('sweep', 'all')) {
    if (-not (Test-Path -LiteralPath $lesson)) { throw "missing tutorial design: $lesson" }
    Write-Host "== sweep: lesson1.dsn =="
    foreach ($c in $sweepConfigs) {
        $routeLine = if ($null -ne $c.second) { "route $($c.route) $($c.second)" } else { "route $($c.route)" }
        $doText = @"
bestsave on best.wir
status_file run.sts
unit mil
rule pcb (clearance 7 (type wire_wire))
rule pcb (width 7)
grid smart (via 1) (wire 1)
fanout 5
$routeLine
clean $($c.clean)
write routes final.rte
report status final.sts
"@
        for ($i = 1; $i -le $c.repeats; $i++) {
            $runDir = Join-Path $OutDir ("sweep\{0}\run{1}" -f $c.name, $i)
            $meta = @{
                mode = 'sweep'; config = $c.name; design = 'lesson1.dsn'
                route_budget = $c.route; route_second = $c.second
                clean_count = $c.clean; run_id = $i; height = $null
            }
            $r = Invoke-RouterRun -DesignPath $lesson -DoText $doText -RunDir $runDir -Meta $meta
            if (-not (Test-Path -LiteralPath (Join-Path $runDir 'final.sts'))) {
                Write-Host ("[retry] {0}/run{1}" -f $c.name, $i)
                $r = Invoke-RouterRun -DesignPath $lesson -DoText $doText -RunDir $runDir -Meta $meta
            }
            Write-Host ("[{0}] {1}/run{2} {3}s writes={4} {5}" -f $r.status, $c.name, $i, $r.seconds, $r.writes, $r.hash.Substring(0, [Math]::Min(12, $r.hash.Length)))
        }
    }
}

if ($Mode -in @('micro', 'all')) {
    $heights = @(40, 60, 80, 100, 120, 140, 160, 180, 200, 220, 230, 240, 250, 260, 270, 280, 340, 400)
    $microDo = @"
bestsave on best.wir
status_file run.sts
unit mil
rule pcb (clearance 6 (type wire_wire))
rule pcb (width 6)
grid smart (via 1) (wire 1)
route 50
clean 2
write routes final.rte
report status final.sts
"@
    Write-Host "== micro: wall height sweep =="
    foreach ($hh in $heights) {
        $tag = 'h{0:d3}' -f $hh
        $runDir = Join-Path $OutDir ("micro\{0}" -f $tag)
        $dsn = Join-Path $runDir 'generated.dsn'
        & $python (Join-Path $here 'make_micro_dsn.py') --height $hh --out $dsn | Out-Null
        $meta = @{
            mode = 'micro'; config = $tag; design = 'micro.dsn'
            route_budget = 50; route_second = $null; clean_count = 2
            run_id = 1; height = $hh
        }
        $r = Invoke-RouterRun -DesignPath $dsn -DoText $microDo -RunDir $runDir -Meta $meta
        if (-not (Test-Path -LiteralPath (Join-Path $runDir 'final.sts'))) {
            Write-Host ("[retry] {0}" -f $tag)
            $r = Invoke-RouterRun -DesignPath $dsn -DoText $microDo -RunDir $runDir -Meta $meta
        }
        Write-Host ("[{0}] {1} {2}s writes={3}" -f $r.status, $tag, $r.seconds, $r.writes)
    }
}

$metrics = Join-Path $OutDir 'metrics.csv'
$chart = Join-Path $OutDir 'curves.svg'
& $python (Join-Path $here 'parse_sts.py') --root $OutDir --out $metrics
& $python (Join-Path $here 'plot_svg.py') --csv $metrics --out $chart
Write-Host "metrics: $metrics"
Write-Host "chart:   $chart"
