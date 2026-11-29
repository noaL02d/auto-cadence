param([int]$ProcessId = 0)

# Lists top-level UIA windows, optionally filtered by process id.

Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes

$root = [System.Windows.Automation.AutomationElement]::RootElement
$all = $root.FindAll([System.Windows.Automation.TreeScope]::Children,
    [System.Windows.Automation.Condition]::TrueCondition)
foreach ($w in $all) {
    if ($ProcessId -gt 0 -and $w.Current.ProcessId -ne $ProcessId) { continue }
    "{0} | {1} | {2}" -f $w.Current.ProcessId, $w.Current.ClassName, $w.Current.Name
}
