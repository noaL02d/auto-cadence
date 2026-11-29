<#
Route a list of boards through the SKILL bridge, one Allegro session per board.

    .\run_boards.ps1 -Boards "D:\a.brd","D:\b.brd","D:\c.brd"

Per board: launch Allegro -> pick product -> load bridge -> cdxRouteBoard ->
save -> screenshot -> close. Everything except the product dialog is scripted;
the dialog is answered with two keystrokes.

Requires: bridge deployed to D:\cdx_bridge (see deploy_bridge.ps1).
#>
param(
    [Parameter(Mandatory = $true)][string[]]$Boards,
    [string]$Exe = "D:\software\Cadence\SPB_25.1\tools\bin\allegro.exe",
    [string]$OutDir = "D:\work_space\Research\Junchi Yan\cadence\demo\routing\out",
    [int]$Port = 9030
)

$ErrorActionPreference = "Continue"
$Wsh = New-Object -ComObject WScript.Shell
$Py = "D:\software\Python\Python314\python.exe"
$Client = "D:\cdx_bridge\bridge_client.py"
$BridgeIl = "D:/work_space/Research/Junchi Yan/cadence/pcb-editor/02_SKILL/bridge/allegro_bridge.il"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

function Send-Line([string]$text) {
    Set-Clipboard -Value $text
    Start-Sleep -Milliseconds 150
    $Wsh.SendKeys('^v')
    Start-Sleep -Milliseconds 150
    $Wsh.SendKeys('{ENTER}')
    Start-Sleep -Milliseconds 400
}

function Wait-Port([int]$port, [int]$seconds = 25) {
    for ($i = 0; $i -lt $seconds; $i++) {
        if (Get-NetTCPConnection -LocalPort $port -State Listen -ErrorAction SilentlyContinue) { return $true }
        Start-Sleep -Seconds 1
    }
    $false
}

$results = @()
foreach ($board in $Boards) {
    $name = [IO.Path]::GetFileNameWithoutExtension($board)
    Write-Output "=== $name ==="

    Get-Process allegro -ErrorAction SilentlyContinue | ForEach-Object { $_.CloseMainWindow() | Out-Null }
    Start-Sleep -Seconds 3
    Get-Process python -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue

    Start-Process -FilePath $Exe -ArgumentList "`"$board`""

    # answer the product-chooser dialog
    $picked = $false
    for ($i = 0; $i -lt 40; $i++) {
        Start-Sleep -Milliseconds 700
        if ($Wsh.AppActivate('Product Choices') -or $Wsh.AppActivate('产品选择')) { $picked = $true; break }
    }
    if ($picked) {
        Start-Sleep -Milliseconds 700
        $Wsh.SendKeys('{DOWN}')
        Start-Sleep -Milliseconds 600
        $Wsh.SendKeys('{ENTER}')
    }
    Write-Output "product dialog: $picked"

    # Older-format designs pop an upgrade confirmation before the board loads.
    Start-Sleep -Seconds 6
    $Wsh.SendKeys('{ENTER}')
    Start-Sleep -Seconds 5
    $Wsh.SendKeys('{ENTER}')

    # wait for the design window
    $ready = $false
    for ($i = 0; $i -lt 40; $i++) {
        Start-Sleep -Seconds 1
        if (Get-Process allegro -ErrorAction SilentlyContinue |
            Where-Object { $_.MainWindowTitle -like "*$name*" }) { $ready = $true; break }
    }
    Write-Output "window ready: $ready"
    if (-not $ready) { $results += [pscustomobject]@{Board=$name; Status='window-timeout'}; continue }

    $null = $Wsh.AppActivate($name)
    Start-Sleep -Milliseconds 800
    Send-Line "skill load(`"$BridgeIl`")"
    Send-Line 'skill abStart()'

    if (-not (Wait-Port $Port)) { $results += [pscustomobject]@{Board=$name; Status='bridge-timeout'}; continue }

    $route = & $Py $Client '(progn (load "D:/work_space/Research/Junchi Yan/cadence/pcb-editor/02_SKILL/bridge/cdx_route.il") (cdxRouteBoard))' 2>&1
    Write-Output "route: $route"

    Send-Line 'save'
    Start-Sleep -Seconds 2
    $Wsh.SendKeys('{ENTER}')      # overwrite confirmation, if any
    Start-Sleep -Seconds 2

    $shot = Join-Path $OutDir "$name.png"
    & "D:\work_space\Research\Junchi Yan\cadence\_shared\scripts\capture_window.ps1" -TitleLike $name -OutFile $shot | Out-Null
    $results += [pscustomobject]@{ Board = $name; Status = 'done'; Route = $route; Shot = $shot }

    Get-Process allegro -ErrorAction SilentlyContinue | ForEach-Object { $_.CloseMainWindow() | Out-Null }
    Start-Sleep -Seconds 3
    Get-Process python -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
}

$results | Format-Table -AutoSize -Wrap
$results | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $OutDir "run_results.json") -Encoding UTF8
