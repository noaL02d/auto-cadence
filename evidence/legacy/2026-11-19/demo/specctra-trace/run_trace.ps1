param(
    [string]$WorkDir = (Join-Path $PSScriptRoot 'work'),
    [string]$Exe = 'D:\software\Cadence\SPB_25.1\tools\bin\32bit\specctra.exe',
    [string]$DoFile = 'trace.do',
    [string]$ItemPrefix = 'Allegro PCB Router 6U',
    [int]$TimeoutSec = 120
)

# Runs Allegro PCB Router once and records a file-level timeline.
# The product-selection dialog is answered with Win32 messages (win32_select.ps1),
# so the whole run is one command with no manual clicks.

$ErrorActionPreference = 'Stop'
$WorkDir = (Resolve-Path $WorkDir).Path
$logDir = Join-Path $WorkDir 'trace'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$stdout = Join-Path $env:TEMP 'specctra_trace.stdout.txt'
$stderr = Join-Path $env:TEMP 'specctra_trace.stderr.txt'

$marks = New-Object System.Collections.Generic.List[object]
function Add-Mark([string]$name, [datetime]$t0) {
    $now = Get-Date
    $marks.Add([pscustomobject]@{
        ms      = [int]($now - $t0).TotalMilliseconds
        seconds = [math]::Round(($now - $t0).TotalSeconds, 3)
        event   = 'ui'
        path    = $name
    })
}

$fsw = New-Object System.IO.FileSystemWatcher
$fsw.Path = $WorkDir
$fsw.Filter = '*'
$fsw.IncludeSubdirectories = $false
$fsw.NotifyFilter = [System.IO.NotifyFilters]'FileName, LastWrite, Size'
$fsw.EnableRaisingEvents = $true

$eventNames = 'Created', 'Changed', 'Deleted', 'Renamed'
foreach ($ev in $eventNames) {
    Register-ObjectEvent -InputObject $fsw -EventName $ev -SourceIdentifier "spt_$ev" | Out-Null
}

$t0 = Get-Date
$p = Start-Process -FilePath $Exe `
    -ArgumentList @('lesson1.dsn', '-do', $DoFile, '-quit', '-s', 'trace_monitor.sts') `
    -WorkingDirectory $WorkDir -PassThru -WindowStyle Hidden `
    -RedirectStandardOutput $stdout -RedirectStandardError $stderr
Add-Mark "process_start pid=$($p.Id)" $t0

# --- answer the product selection dialog -------------------------------------
$select = Join-Path $PSScriptRoot 'win32_select.ps1'
$deadline = (Get-Date).AddSeconds(25)
$done = $false
while (-not $done -and (Get-Date) -lt $deadline -and -not $p.HasExited) {
    Start-Sleep -Milliseconds 900
    $out = & powershell -NoProfile -ExecutionPolicy Bypass -File $select -ItemPrefix $ItemPrefix 2>&1
    if ($LASTEXITCODE -eq 0) {
        $done = $true
        Add-Mark "selected: $ItemPrefix" $t0
    }
}

$exited = $p.WaitForExit($TimeoutSec * 1000)
if (-not $exited) { try { $p.Kill() } catch {} }
Add-Mark 'process_exit' $t0
Start-Sleep -Milliseconds 400

$rows = Get-Event |
    Where-Object { $_.SourceIdentifier -like 'spt_*' } |
    ForEach-Object {
        $path = ''
        if ($_.SourceEventArgs -and $_.SourceEventArgs.FullPath) { $path = $_.SourceEventArgs.FullPath }
        [pscustomobject]@{
            ms      = [int]($_.TimeGenerated - $t0).TotalMilliseconds
            seconds = [math]::Round(($_.TimeGenerated - $t0).TotalSeconds, 3)
            event   = $_.SourceIdentifier -replace '^spt_', ''
            path    = $path.Replace($WorkDir, '.')
        }
    }

foreach ($ev in $eventNames) { Unregister-Event -SourceIdentifier "spt_$ev" -ErrorAction SilentlyContinue }
$fsw.EnableRaisingEvents = $false
$fsw.Dispose()

$all = @()
$all += @($rows | Where-Object { $_ })
$all += @($marks | Where-Object { $_ })
$all = $all | Sort-Object { [int]$_.ms }
$all | Format-Table -AutoSize | Out-String -Width 200 | Write-Output

$csv = Join-Path $logDir 'timeline.csv'
$all | Export-Csv -NoTypeInformation -Encoding UTF8 -Path $csv

[pscustomobject]@{
    exited    = $exited
    exit_code = if ($exited) { $p.ExitCode } else { $null }
    elapsed_s = [math]::Round(((Get-Date) - $t0).TotalSeconds, 2)
    events    = $all.Count
    timeline  = $csv
} | Format-List

$sts = Join-Path $WorkDir 'trace_monitor.sts'
if (Test-Path $sts) {
    "`n=== trace_monitor.sts ==="
    Get-Content $sts -TotalCount 80
}
