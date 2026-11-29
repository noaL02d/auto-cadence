<#
Copy the bridge to a space-free runtime directory.

Why: SKILL's ipcBeginProcess splits its command string on spaces, so a helper
path containing "Junchi Yan" silently fails to start (python exits at once and
the port never opens).
#>
param(
    [string]$Target = "D:\cdx_bridge"
)

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
New-Item -ItemType Directory -Force -Path $Target | Out-Null
Copy-Item (Join-Path $here "bridge_helper.py") $Target -Force
Copy-Item (Join-Path $here "bridge_client.py") $Target -Force

Write-Output "deployed to $Target"
Get-ChildItem $Target | Select-Object Name, Length, LastWriteTime | Format-Table -AutoSize
