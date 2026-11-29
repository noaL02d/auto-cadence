<#
Watchdog for the SKILL bridge.

- Kills orphan bridge_helper processes when no Allegro is running (they hold 9030).
- Reports bridge health; relaunches Allegro if it is gone.
- Cannot click the product dialog: tick "Use as default" once, or run boot.scr manually.
#>
param(
    [string]$Board = "D:\work_space\Research\Junchi Yan\cadence\_shared\samples\cds_routed_25.1.brd",
    [int]$Port = 9030,
    [int]$IntervalSeconds = 30,
    [switch]$Once
)

$exe = "D:\software\Cadence\SPB_25.1\tools\bin\allegro.exe"

function Test-Bridge {
    (Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue) -ne $null
}

function Clear-OrphanHelpers {
    if (-not (Get-Process allegro -ErrorAction SilentlyContinue)) {
        Get-Process python -ErrorAction SilentlyContinue | Where-Object {
            $_.Path -like "*python*"
        } | ForEach-Object {
            Write-Output "killing orphan helper pid=$($_.Id)"
            Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue
        }
    }
}

while ($true) {
    $alive = Get-Process allegro -ErrorAction SilentlyContinue
    if (-not $alive) {
        Clear-OrphanHelpers
        Write-Output "allegro not running, launching: $Board"
        Start-Process -FilePath $exe -ArgumentList "`"$Board`""
        Start-Sleep -Seconds 15
        Write-Output "NOTE: if the product dialog is up, pick a product and tick 'Use as default',"
        Write-Output "      then run the two SKILL lines from bridge\README.md once."
    } elseif (-not (Test-Bridge)) {
        Write-Output "allegro is up but port $Port is not listening -> bridge not started in this session"
    } else {
        Write-Output "bridge OK on 127.0.0.1:$Port"
    }
    if ($Once) { break }
    Start-Sleep -Seconds $IntervalSeconds
}
