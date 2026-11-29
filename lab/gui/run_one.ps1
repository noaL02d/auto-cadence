param(
    [Parameter(Mandatory=$true)][string]$InputFile,
    [Parameter(Mandatory=$true)][string]$Task,
    [string]$OutDir = 'D:\cdx_gui_out',
    [string]$TasksPath = ''
)

# Executes one (file, task) pair. Prints human-readable progress and one
# "RESULT {json}" line at the end, which the GUI parses.

$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
if (-not $TasksPath) { $TasksPath = Join-Path $here 'tasks.json' }
$bin = 'D:\software\Cadence\SPB_25.1\tools\bin'
$stage = 'D:\cdx_batch'

$tasks = (Get-Content -Raw -Encoding UTF8 -LiteralPath $TasksPath | ConvertFrom-Json).tasks
$t = $tasks | Where-Object { $_.id -eq $Task } | Select-Object -First 1
if (-not $t) { throw "unknown task: $Task" }

$name = [IO.Path]::GetFileNameWithoutExtension($InputFile)
$work = Join-Path $OutDir ("{0}__{1}" -f $name, $Task)
New-Item -ItemType Directory -Force -Path $work | Out-Null
$log = Join-Path $work 'run.log'
function Say([string]$s) {
    $line = "[{0}] {1}" -f (Get-Date).ToString('HH:mm:ss'), $s
    Add-Content -LiteralPath $log -Value $line -Encoding UTF8
    Write-Output $line
}

Say "task=$Task file=$([IO.Path]::GetFileName($InputFile))"
Say "workdir=$work"

$ext = [IO.Path]::GetExtension($InputFile).ToLower()
if ($t.applies -notcontains $ext.TrimStart('.')) {
    Say "skip: task expects $($t.applies -join '/'), got $ext"
    'RESULT ' + (@{ status = 'skipped'; task = $Task; file = $InputFile } | ConvertTo-Json -Compress)
    exit 0
}

$design = 'design.brd'
if ($ext -eq '.dsn') { $design = 'design.dsn' }
Copy-Item -LiteralPath $InputFile -Destination (Join-Path $work $design) -Force

$result = [ordered]@{
    status = 'failed'
    task = $Task
    file = [IO.Path]::GetFileName($InputFile)
    workdir = $work
    seconds = 0
    outputs = @()
    metrics = @{}
    exit_code = $null
}
$t0 = Get-Date

try {
    switch ($t.runner) {
        'cli' {
            if ($t.prepare -eq 'art_param') {
                Set-Content -LiteralPath (Join-Path $work 'art_param.txt') -Encoding ASCII `
                    -Value "DEVICE_TYPE = GERBER_RS274X`r`nOUTPUT_UNITS = INCH`r`n"
                Say 'prepared art_param.txt'
            }
            $tool = Join-Path $bin $t.tool
            Say "run: $($t.tool) $($t.args -join ' ')"
            $p = Start-Process -FilePath $tool -ArgumentList $t.args -WorkingDirectory $work -PassThru `
                -WindowStyle Hidden -RedirectStandardOutput (Join-Path $work 'stdout.txt') `
                -RedirectStandardError (Join-Path $work 'stderr.txt')
            if (-not $p.WaitForExit(600000)) { try { $p.Kill() } catch {}; throw 'timeout' }
            $p.Refresh()
            $ec = $null
            try { $ec = $p.ExitCode } catch {}
            if ($null -eq $ec) { $ec = 0 }
            $result.exit_code = $ec
            Say "exit=$ec"
            foreach ($pat in @($t.expect)) {
                $hits = @(Get-ChildItem -LiteralPath $work -Filter $pat -ErrorAction SilentlyContinue)
                foreach ($h in $hits) {
                    Say ("output: {0} ({1} bytes)" -f $h.Name, $h.Length)
                    $result.outputs += $h.Name
                }
                if ($hits.Count -eq 0) { Say "missing expected output: $pat" }
            }
            $result.status = 'ok'
            if ($ec -ne 0) { $result.status = 'warning' }
        }
        'router' {
            . (Join-Path $here '..\batch\supervisor.ps1')
            $policy = Read-Policy (Join-Path $here '..\batch\policy.json')
            Copy-Item -LiteralPath (Join-Path $here $t.do) -Destination (Join-Path $work $t.do) -Force
            $sentinel = Join-Path $work 'trace_final.sts'
            if ($t.do -eq 'fanout.do') { $sentinel = Join-Path $work 'fanout_final.sts' }
            Say "run: specctra -do $($t.do)"
            $r = Invoke-SupervisedRun -Exe (Join-Path $bin '32bit\specctra.exe') `
                -ArgList @('design.dsn', '-do', $t.do, '-quit', '-s', 'monitor.sts') `
                -WorkDir $work -RunDir $work -Policy $policy -TimeoutSec 600 -Sentinel $sentinel
            $result.exit_code = $r.exit_code
            $result.status = if ($r.sentinel) { 'ok' } else { 'failed' }
            if (Test-Path -LiteralPath $sentinel) {
                $txt = Get-Content -Raw -LiteralPath $sentinel
                if ($txt -match 'Completion\s*=\s*([\d.]+)%') { $result.metrics.completion = [double]$matches[1] }
                if ($txt -match 'Unconnections\s*=\s*(\d+)') { $result.metrics.unconnected = [int]$matches[1] }
                if ($txt -match 'Total Vias=(\d+)') { $result.metrics.vias = [int]$matches[1] }
            }
            Say ("completion={0} unconnected={1} vias={2}" -f $result.metrics.completion, $result.metrics.unconnected, $result.metrics.vias)
        }
        'editor' {
            . (Join-Path $here '..\batch\supervisor.ps1')
            $policy = Read-Policy (Join-Path $here '..\batch\policy.json')
            New-Item -ItemType Directory -Force -Path (Join-Path $stage 'out') | Out-Null
            Copy-Item -LiteralPath (Join-Path $here 'tasks.il') -Destination (Join-Path $stage 'tasks.il') -Force

            $uprev = Join-Path $bin 'allegro_uprev.exe'
            $up = Start-Process -FilePath $uprev -ArgumentList @('design.brd', 'design_up.brd') `
                -WorkingDirectory $work -PassThru -WindowStyle Hidden `
                -RedirectStandardOutput (Join-Path $work 'uprev.txt') `
                -RedirectStandardError (Join-Path $work 'uprev.err')
            if (-not $up.WaitForExit(300000)) { try { $up.Kill() } catch {} }
            $target = 'design.brd'
            if ((Test-Path -LiteralPath (Join-Path $work 'design_up.brd')) -and
                ((Get-Item -LiteralPath (Join-Path $work 'design_up.brd')).Length -gt 0)) { $target = 'design_up.brd' }
            Say "uprev target=$target"

            $outSkill = ($work -replace '\\', '/') + '/' + $t.expect[0]
            $scr = @(
                'skill load("D:/cdx_batch/tasks.il")'
                ('skill {0}("{1}")' -f $t.skill, $outSkill)
                'exit'
            ) -join "`r`n"
            Set-Content -LiteralPath (Join-Path $work 'run.scr') -Value $scr -Encoding ASCII

            $sentinel = Join-Path $work $t.expect[0]
            $r = Invoke-SupervisedRun -Exe (Join-Path $bin 'allegro.exe') `
                -ArgList @($target, '-s', 'run.scr') -WorkDir $work -RunDir $work `
                -Policy $policy -TimeoutSec 300 -Sentinel $sentinel
            $result.exit_code = $r.exit_code
            $result.status = if ($r.sentinel) { 'ok' } else { 'failed' }
            if (Test-Path -LiteralPath $sentinel) {
                foreach ($line in Get-Content -LiteralPath $sentinel) {
                    if ($line -match '^(\w+)=(\d+)') { $result.metrics[$matches[1]] = [int]$matches[2] }
                }
            }
            Say ("metrics: " + (($result.metrics.GetEnumerator() | ForEach-Object { "$($_.Key)=$($_.Value)" }) -join ' '))
        }
        'open' {
            . (Join-Path $here '..\batch\supervisor.ps1')
            $policy = Read-Policy (Join-Path $here '..\batch\policy.json')
            $scr = ''
            if ($t.command) {
                $scr = @(
                    ('skill axlShell("{0}")' -f $t.command)
                ) -join "`r`n"
                Set-Content -LiteralPath (Join-Path $work 'open.scr') -Value $scr -Encoding ASCII
            }
            $args = @('design.brd')
            if ($scr) { $args += @('-s', 'open.scr') }
            Say "open for manual work, command=$($t.command)"
            $r = Invoke-SupervisedRun -Exe (Join-Path $bin 'allegro.exe') -ArgList $args `
                -WorkDir $work -RunDir $work -Policy $policy -TimeoutSec 25 -Detach
            $result.status = 'opened'
            $result.exit_code = $r.exit_code
        }
        default { throw "unknown runner: $($t.runner)" }
    }
} catch {
    Say "ERROR: $($_.Exception.Message)"
    $result.status = 'error'
}

$result.seconds = [math]::Round(((Get-Date) - $t0).TotalSeconds, 2)
Say ("done: {0} in {1}s" -f $result.status, $result.seconds)

$json = $result | ConvertTo-Json -Depth 5 -Compress
Set-Content -LiteralPath (Join-Path $work 'result.json') -Value $json -Encoding UTF8
'RESULT ' + $json
