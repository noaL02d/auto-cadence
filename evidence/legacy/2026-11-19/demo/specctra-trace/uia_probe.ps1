param(
    [string]$WorkDir = (Join-Path $PSScriptRoot 'run2'),
    [string]$Exe = 'D:\software\Cadence\SPB_25.1\tools\bin\32bit\specctra.exe'
)

$WorkDir = (Resolve-Path $WorkDir).Path
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$p = Start-Process -FilePath $Exe `
    -ArgumentList @('lesson1.dsn', '-do', 'trace.do', '-quit') `
    -WorkingDirectory $WorkDir -PassThru -WindowStyle Hidden
Start-Sleep -Seconds 4

$root = [System.Windows.Automation.AutomationElement]::RootElement
$top = $root.FindAll([System.Windows.Automation.TreeScope]::Children,
    [System.Windows.Automation.Condition]::TrueCondition)

"=== top-level windows ==="
foreach ($w in $top) {
    "{0} | {1} | {2}" -f $w.Current.ControlType.ProgrammaticName, $w.Current.Name, $w.Current.ClassName
}

$main = $null
foreach ($w in $top) {
    if ($w.Current.Name -like '*Allegro PCB Router*') { $main = $w; break }
}

if ($main) {
    "`n=== descendants of '$($main.Current.Name)' ==="
    $all = $main.FindAll([System.Windows.Automation.TreeScope]::Descendants,
        [System.Windows.Automation.Condition]::TrueCondition)
    $n = 0
    foreach ($e in $all) {
        $pats = ($e.GetSupportedPatterns() | ForEach-Object { $_.ProgrammaticName }) -join ','
        "{0} | {1} | {2} | {3}" -f $e.Current.ControlType.ProgrammaticName, $e.Current.Name, $e.Current.ClassName, $pats
        $n++
        if ($n -ge 60) { break }
    }
}

try { $p.Kill() } catch {}
