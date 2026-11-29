param(
    [string]$WindowPattern = '*ALLEGRO*',
    [string]$Product = 'Allegro X Designer Plus',
    [switch]$ListOnly
)

# Drives the Qt product-choices dialog through UI Automation.
# No localized strings are used: the window is matched by an ASCII substring and the
# OK button is the first enabled Button inside the content frame.

Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

function Find-Window([string]$pattern) {
    $root = [System.Windows.Automation.AutomationElement]::RootElement
    $all = $root.FindAll([System.Windows.Automation.TreeScope]::Children,
        [System.Windows.Automation.Condition]::TrueCondition)
    foreach ($w in $all) {
        if ($w.Current.Name -like $pattern) { return $w }
    }
    return $null
}

$win = Find-Window $WindowPattern
if (-not $win) { throw "window not found: $WindowPattern" }
"window: $($win.Current.Name)"

if ($ListOnly) {
    $all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants,
        [System.Windows.Automation.Condition]::TrueCondition)
    foreach ($e in $all) {
        $pats = ($e.GetSupportedPatterns() | ForEach-Object { $_.ProgrammaticName }) -join ','
        "{0} | {1} | {2} | {3}" -f $e.Current.ControlType.ProgrammaticName, $e.Current.Name, $e.Current.AutomationId, $pats
    }
    return
}

$liCond = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
    [System.Windows.Automation.ControlType]::ListItem)
$items = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants, $liCond)
$target = $null
foreach ($it in $items) {
    if ($it.Current.Name -eq $Product) { $target = $it; break }
}
if (-not $target -and $items.Count -gt 0) { $target = $items.Item(0) }
if (-not $target) { throw 'no list items found' }

$target.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select()
"selected: $($target.Current.Name)"
Start-Sleep -Milliseconds 250

# content frame first (skips the title-bar buttons)
$frameCond = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::AutomationIdProperty,
    'DialogContainerFrame.frame')
$scope = $win.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $frameCond)
if (-not $scope) { $scope = $win }

$btnCond = New-Object System.Windows.Automation.PropertyCondition(
    [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
    [System.Windows.Automation.ControlType]::Button)
$buttons = $scope.FindAll([System.Windows.Automation.TreeScope]::Descendants, $btnCond)
if ($buttons.Count -eq 0) { throw 'no buttons found' }

# Document order inside the content frame is OK, Cancel, Use..., Help.
# Take the first one and wait for it to enable; never fall through to Cancel.
$ok = $buttons.Item(0)
for ($i = 0; $i -lt 20 -and -not $ok.Current.IsEnabled; $i++) {
    Start-Sleep -Milliseconds 150
}
if (-not $ok.Current.IsEnabled) { throw 'OK button stayed disabled' }

$ok.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
"clicked: $($ok.Current.Name)"
