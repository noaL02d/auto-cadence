# policy_selftest.ps1 — check that policy rules resolve as intended, no GUI needed.

$ErrorActionPreference = 'Stop'
$here = $PSScriptRoot
. (Join-Path $here 'supervisor.ps1')
$policy = Read-Policy (Join-Path $here 'policy.json')

function New-Ctx([hashtable]$h) {
    return [pscustomobject]@{
        kind = $h.kind
        title = $h.title
        text = $h.text
        class = $h.class
        automationIds = @($h.automationIds)
        controls = @($h.controls)
        element = $null
        handle = [IntPtr]::Zero
    }
}

$cases = @(
    @{ name = 'qt-product'; expect = 'qt-product'; ctx = (New-Ctx @{
        kind = 'uia'; title = 'Cadence 25.1 ALLEGRO 产品选择'; text = 'Allegro X Designer Plus';
        class = 'Qt5159QWindow'; automationIds = @('productsList'); controls = @() }) },
    @{ name = 'mfc-product'; expect = 'mfc-product'; ctx = (New-Ctx @{
        kind = 'win32'; title = 'Allegro PCB Router Version 25.1 Product Selection'; text = 'Select Highlighted Product';
        class = '#32770'; automationIds = @();
        controls = @([pscustomobject]@{ handle = [IntPtr]1; class = 'ListBox'; text = '' }) }) },
    @{ name = 'upgrade'; expect = 'upgrade-accept'; ctx = (New-Ctx @{
        kind = 'uia'; title = 'Allegro'; text = 'This design is from an older version. Convert?';
        class = 'Qt'; automationIds = @(); controls = @() }) },
    @{ name = 'license'; expect = 'license-fatal'; ctx = (New-Ctx @{
        kind = 'win32'; title = 'License'; text = 'No licenses available';
        class = '#32770'; automationIds = @(); controls = @() }) },
    @{ name = 'drc'; expect = 'drc-warning'; ctx = (New-Ctx @{
        kind = 'uia'; title = 'Allegro'; text = 'DRC violations found: 3';
        class = 'Qt'; automationIds = @(); controls = @() }) },
    @{ name = 'unknown'; expect = '<none>'; ctx = (New-Ctx @{
        kind = 'uia'; title = 'Something'; text = 'Nothing matches here';
        class = 'Qt'; automationIds = @(); controls = @() }) }
)

$fail = 0
foreach ($c in $cases) {
    $r = Resolve-Rule $policy $c.ctx
    $got = '<none>'
    if ($r) { $got = $r.id }
    $ok = ($got -eq $c.expect)
    if (-not $ok) { $fail++ }
    "{0,-8} {1,-14} expect={2,-16} got={3}" -f $(if ($ok) { 'PASS' } else { 'FAIL' }), $c.name, $c.expect, $got
}

if ($fail -gt 0) { exit 1 }
'all policy cases pass'
