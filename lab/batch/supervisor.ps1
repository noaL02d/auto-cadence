# supervisor.ps1 — run one GUI process under a declarative dialog policy.
#
# policy.json holds ordered rules:
#   match: kind / class / title / text / has_automation_id / has_control
#   action: select_product / select_list_item / click_button / send_keys / close / abort / none
#
# UIA is used for Qt windows; Win32 messages are used for MFC dialogs.

Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms

Add-Type @"
using System;
using System.Text;
using System.Collections.Generic;
using System.Runtime.InteropServices;

public class Sup32 {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, int m, IntPtr w, IntPtr l);
    [DllImport("user32.dll", EntryPoint="SendMessageA", CharSet=CharSet.Ansi)] public static extern IntPtr SendMessageStr(IntPtr h, int m, IntPtr w, string l);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, uint dx, uint dy, uint data, UIntPtr extra);

    public struct RECT { public int Left, Top, Right, Bottom; }

    public static void Click(int x, int y) {
        SetCursorPos(x, y);
        mouse_event(0x0002, 0, 0, 0, UIntPtr.Zero);
        mouse_event(0x0004, 0, 0, 0, UIntPtr.Zero);
    }
    public static List<IntPtr> Tops() {
        var l = new List<IntPtr>();
        EnumWindows((h, x) => { l.Add(h); return true; }, IntPtr.Zero);
        return l;
    }
    public static List<IntPtr> Kids(IntPtr p) {
        var l = new List<IntPtr>();
        EnumChildWindows(p, (h, x) => { l.Add(h); return true; }, IntPtr.Zero);
        return l;
    }
    public static uint PidOf(IntPtr h) { uint p; GetWindowThreadProcessId(h, out p); return p; }
    public static string Text(IntPtr h) { var s = new StringBuilder(512); GetWindowText(h, s, s.Capacity); return s.ToString(); }
    public static string Cls(IntPtr h) { var s = new StringBuilder(128); GetClassName(h, s, s.Capacity); return s.ToString(); }
}
"@

function Read-Policy([string]$path) {
    return (Get-Content -Raw -Encoding UTF8 -LiteralPath $path | ConvertFrom-Json)
}

function Get-UiaTopWindows {
    try {
        $root = [System.Windows.Automation.AutomationElement]::RootElement
        return $root.FindAll([System.Windows.Automation.TreeScope]::Children,
            [System.Windows.Automation.Condition]::TrueCondition)
    } catch { return @() }
}

function Get-UiaButtons($win) {
    $cond = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
        [System.Windows.Automation.ControlType]::Button)
    $frameCond = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::AutomationIdProperty,
        'DialogContainerFrame.frame')
    $frame = $win.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $frameCond)
    $scope = $win
    if ($frame) { $scope = $frame }
    $col = $scope.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond)
    $out = @()
    foreach ($b in $col) {
        if ($b.Current.AutomationId -like 'DialogContainerFrame.DialogTitleBarFrame*') { continue }
        $out += $b
    }
    return $out
}

function Get-UiaContext($win) {
    $parts = @()
    $ids = @()
    try {
        $all = $win.FindAll([System.Windows.Automation.TreeScope]::Descendants,
            [System.Windows.Automation.Condition]::TrueCondition)
    } catch { $all = @() }
    $n = 0
    foreach ($e in $all) {
        if ($e.Current.Name) { $parts += $e.Current.Name }
        if ($e.Current.AutomationId) { $ids += $e.Current.AutomationId }
        $n++
        if ($n -ge 2500) { break }
    }
    return [pscustomobject]@{
        kind = 'uia'
        title = $win.Current.Name
        text = ($win.Current.Name + "`n" + (($parts | Select-Object -Unique) -join "`n"))
        class = $win.Current.ClassName
        automationIds = $ids
        controls = @()
        element = $win
        handle = [IntPtr]$win.Current.NativeWindowHandle
    }
}

function Get-Win32Context([IntPtr]$h) {
    $kids = [Sup32]::Kids($h)
    $parts = @()
    $controls = @()
    foreach ($k in $kids) {
        $c = [Sup32]::Cls($k)
        $t = [Sup32]::Text($k)
        if ($t) { $parts += $t }
        $controls += [pscustomobject]@{ handle = $k; class = $c; text = $t }
    }
    return [pscustomobject]@{
        kind = 'win32'
        title = [Sup32]::Text($h)
        text = ([Sup32]::Text($h) + "`n" + ($parts -join "`n"))
        class = [Sup32]::Cls($h)
        automationIds = @()
        controls = $controls
        element = $null
        handle = $h
    }
}

function Test-MainWindow([string]$title) {
    if ($title -like '*.brd*') { return $true }
    if ($title -like '*.dsn*') { return $true }
    if ($title -like '*Project:*') { return $true }
    if ($title -like '*- cct') { return $true }
    if ($title -like '*PCB Router*') { return $true }
    if ($title -like '*Designer Plus*') { return $true }
    return $false
}

function Match-Rule($rule, $ctx) {
    $m = $rule.match
    if (-not $m) { return $true }
    if ($m.kind -and $ctx.kind -ne $m.kind) { return $false }
    if ($m.class -and $ctx.class -notmatch $m.class) { return $false }
    if ($m.title -and $ctx.title -notmatch $m.title) { return $false }
    if ($m.text -and $ctx.text -notmatch $m.text) { return $false }
    if ($m.has_automation_id -and -not ($ctx.automationIds -contains $m.has_automation_id)) { return $false }
    if ($m.has_control -and -not (@($ctx.controls | Where-Object { $_.class -eq $m.has_control }).Count)) { return $false }
    return $true
}

function Resolve-Rule($policy, $ctx) {
    $rules = @($policy.rules | Sort-Object { [int]$_.priority })
    foreach ($r in $rules) {
        if (Match-Rule $r $ctx) { return $r }
    }
    return $null
}

function Invoke-UiaElement($el) {
    foreach ($pat in $el.GetSupportedPatterns()) {
        $n = $pat.ProgrammaticName
        try {
            if ($n -like '*InvokePattern*') { $el.GetCurrentPattern($pat).Invoke(); return 'invoke' }
            if ($n -like '*SelectionItemPattern*') { $el.GetCurrentPattern($pat).Select(); return 'select' }
        } catch {}
    }
    return $null
}

function Click-Element($el) {
    try {
        $r = $el.Current.BoundingRectangle
        if ($r.Width -le 0 -or $r.Height -le 0) { return $false }
        [Sup32]::Click([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2))
        return $true
    } catch { return $false }
}

function Save-WindowPng([IntPtr]$h, [string]$path) {
    try {
        $r = New-Object Sup32+RECT
        if (-not [Sup32]::GetWindowRect($h, [ref]$r)) { return $false }
        $w = $r.Right - $r.Left
        $ht = $r.Bottom - $r.Top
        if ($w -le 0 -or $ht -le 0) { return $false }
        $bmp = New-Object System.Drawing.Bitmap $w, $ht
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $hdc = $g.GetHdc()
        [void][Sup32]::PrintWindow($h, $hdc, 2)
        $g.ReleaseHdc($hdc)
        $g.Dispose()
        $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
        $bmp.Dispose()
        return $true
    } catch { return $false }
}

function Select-UiaButton($win, $action) {
    $buttons = @(Get-UiaButtons $win)
    $chosen = $null
    if ($action.text) {
        foreach ($b in $buttons) { if ($b.Current.Name -match $action.text) { $chosen = $b; break } }
    }
    if (-not $chosen -and $null -ne $action.index) {
        $i = [int]$action.index
        if ($buttons.Count -gt $i) { $chosen = $buttons[$i] }
    }
    # document order is OK, Cancel, ...; never pick "first enabled" (that is Cancel
    # while OK is still disabled).
    if (-not $chosen) { $chosen = $buttons | Select-Object -First 1 }
    if (-not $chosen) { return '' }
    for ($k = 0; $k -lt 20 -and -not $chosen.Current.IsEnabled; $k++) { Start-Sleep -Milliseconds 150 }
    if (-not $chosen.Current.IsEnabled) { return '' }
    if (-not (Invoke-UiaElement $chosen)) { [void](Click-Element $chosen) }
    return $chosen.Current.Name
}

function Invoke-QtOk($win) {
    # Finds the button that flips disabled -> enabled after the list selection.
    # This is the OK button, independent of language and document order.
    $cond = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
        [System.Windows.Automation.ControlType]::Button)
    $frameCond = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::AutomationIdProperty,
        'DialogContainerFrame.frame')
    $frame = $win.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $frameCond)
    $scope = $win
    if ($frame) { $scope = $frame }
    $col = $scope.FindAll([System.Windows.Automation.TreeScope]::Descendants, $cond)
    $n = $col.Count
    if ($n -eq 0) { return '' }
    $before = @()
    for ($i = 0; $i -lt $n; $i++) { $before += [bool]$col.Item($i).Current.IsEnabled }
    $ok = $null
    for ($t = 0; $t -lt 20 -and -not $ok; $t++) {
        Start-Sleep -Milliseconds 150
        for ($i = 0; $i -lt $n; $i++) {
            $b = $col.Item($i)
            if ($b.Current.IsEnabled -and -not $before[$i]) { $ok = $b; break }
        }
    }
    if (-not $ok -and $col.Item(0).Current.IsEnabled) { $ok = $col.Item(0) }
    if (-not $ok) { return '' }
    if (-not (Invoke-UiaElement $ok)) { [void](Click-Element $ok) }
    return $ok.Current.Name
}

function Invoke-RuleAction($action, $ctx, $policy, [string]$runDir) {
    if (-not $action) { return [pscustomobject]@{ text = ''; fatal = $false } }
    try { [void][Sup32]::SetForegroundWindow($ctx.handle) } catch {}
    switch ($action.type) {
        'abort' { return [pscustomobject]@{ text = 'abort'; fatal = $true } }
        'none'  { return [pscustomobject]@{ text = 'none'; fatal = $false } }
        'close' {
            try { [void][Sup32]::PostMessage($ctx.handle, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) } catch {}
            return [pscustomobject]@{ text = 'close'; fatal = $false }
        }
        'send_keys' {
            try { [System.Windows.Forms.SendKeys]::SendWait($action.value) } catch {}
            return [pscustomobject]@{ text = "keys:$($action.value)"; fatal = $false }
        }
        'select_product' {
            $list = $ctx.element.FindFirst([System.Windows.Automation.TreeScope]::Descendants,
                (New-Object System.Windows.Automation.PropertyCondition(
                    [System.Windows.Automation.AutomationElement]::AutomationIdProperty, 'productsList')))
            if (-not $list) { return [pscustomobject]@{ text = 'no productsList'; fatal = $false } }
            $items = $list.FindAll([System.Windows.Automation.TreeScope]::Children,
                (New-Object System.Windows.Automation.PropertyCondition(
                    [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
                    [System.Windows.Automation.ControlType]::ListItem)))
            $target = $null
            foreach ($it in $items) { if ($it.Current.Name -eq $action.value) { $target = $it; break } }
            if (-not $target) {
                foreach ($it in $items) { if ($it.Current.Name -like ($action.value + '*')) { $target = $it; break } }
            }
            if (-not $target -and $items.Count -gt 0) { $target = $items.Item(0) }
            if (-not $target) { return [pscustomobject]@{ text = 'no items'; fatal = $false } }
            # Select() does enable OK on this Qt dialog even though IsSelected
            # reads false. Fall back to a real click only if OK stays disabled.
            [void](Invoke-UiaElement $target)
            Start-Sleep -Milliseconds 300
            $probe = @(Get-UiaButtons $ctx.element)
            for ($k = 0; $k -lt 4 -and ($probe.Count -eq 0 -or -not $probe[0].Current.IsEnabled); $k++) {
                [void](Click-Element $target)
                Start-Sleep -Milliseconds 250
                $probe = @(Get-UiaButtons $ctx.element)
            }
            $btn = Invoke-QtOk $ctx.element
            return [pscustomobject]@{ text = "select:$($target.Current.Name) | ok:$btn"; fatal = $false }
        }
        'click_button' {
            if ($ctx.kind -eq 'uia') {
                $btn = Select-UiaButton $ctx.element $action
                return [pscustomobject]@{ text = "click:$btn"; fatal = $false }
            }
            $btns = @($ctx.controls | Where-Object { $_.class -eq 'Button' -and $_.text })
            $chosen = $null
            if ($action.text) { $chosen = $btns | Where-Object { $_.text -match $action.text } | Select-Object -First 1 }
            if (-not $chosen -and $null -ne $action.index -and $btns.Count -gt [int]$action.index) {
                $chosen = $btns[[int]$action.index]
            }
            if (-not $chosen) { $chosen = $btns | Select-Object -First 1 }
            if (-not $chosen) { return [pscustomobject]@{ text = 'no button'; fatal = $false } }
            [void][Sup32]::SendMessage($chosen.handle, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
            return [pscustomobject]@{ text = "click:$($chosen.text)"; fatal = $false }
        }
        'select_list_item' {
            $list = $ctx.controls | Where-Object { $_.class -eq 'ListBox' } | Select-Object -First 1
            if (-not $list) { return [pscustomobject]@{ text = 'no listbox'; fatal = $false } }
            $idx = [int][Sup32]::SendMessageStr($list.handle, 0x018F, [IntPtr](-1), $action.prefix)
            $text = "list:$idx"
            if ($idx -ge 0) { [void][Sup32]::SendMessage($list.handle, 0x0186, [IntPtr]$idx, [IntPtr]::Zero) }
            $btns = @($ctx.controls | Where-Object { $_.class -eq 'Button' -and $_.text })
            $chosen = $null
            if ($action.button_text) { $chosen = $btns | Where-Object { $_.text -match $action.button_text } | Select-Object -First 1 }
            if (-not $chosen) { $chosen = $btns | Select-Object -First 1 }
            if ($chosen) {
                [void][Sup32]::SendMessage($chosen.handle, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
                $text += " | click:$($chosen.text)"
            }
            return [pscustomobject]@{ text = $text; fatal = $false }
        }
        default { return [pscustomobject]@{ text = "unknown action:$($action.type)"; fatal = $false } }
    }
}

function Add-UnknownRecord([string]$runDir, $ctx, $result) {
    try {
        $snippet = $ctx.text
        if ($snippet.Length -gt 120) { $snippet = $snippet.Substring(0, 120) }
        $rec = [pscustomobject]@{
            time = (Get-Date).ToString('s')
            kind = $ctx.kind
            title = $ctx.title
            text = $snippet
            action_taken = $result.text
            suggested_rule = [pscustomobject]@{
                id = 'TODO-review'
                priority = 100
                match = [pscustomobject]@{ kind = $ctx.kind; title = [regex]::Escape($ctx.title) }
                action = [pscustomobject]@{ type = 'click_button'; index = 0 }
                capture = $true
            }
        }
        $rec | ConvertTo-Json -Depth 6 -Compress |
            Add-Content -LiteralPath (Join-Path $runDir 'unknown_dialogs.json') -Encoding UTF8
    } catch {}
}

function Invoke-SupervisedRun {
    param(
        [Parameter(Mandatory=$true)][string]$Exe,
        [Parameter(Mandatory=$true)][string[]]$ArgList,
        [Parameter(Mandatory=$true)][string]$WorkDir,
        [Parameter(Mandatory=$true)][string]$RunDir,
        [Parameter(Mandatory=$true)]$Policy,
        [int]$TimeoutSec = 180,
        [string]$Sentinel = '',
        [int]$PollMs = 0,
        [switch]$Observe,
        [switch]$Detach
    )

    New-Item -ItemType Directory -Force -Path $RunDir | Out-Null
    if ($PollMs -le 0) { $PollMs = [int]$Policy.defaults.poll_ms }
    if ($PollMs -le 0) { $PollMs = 600 }
    $maxUnknown = 8
    if ($Policy.defaults.max_unknown) { $maxUnknown = [int]$Policy.defaults.max_unknown }

    $t0 = Get-Date
    $proc = Start-Process -FilePath $Exe -ArgumentList $ArgList -WorkingDirectory $WorkDir -PassThru
    $handled = @{}
    $dialogs = @()
    $status = 'unknown'
    $aborted = $false
    $detached = $false
    $unknownCount = 0

    for ($i = 0; $i -lt 50000; $i++) {
        if ($proc.HasExited) { $status = 'exited'; break }
        if (((Get-Date) - $t0).TotalSeconds -gt $TimeoutSec) { $status = 'timeout'; break }

        # ---- Qt / UIA ----
        foreach ($w in (Get-UiaTopWindows)) {
          try {
            $h = [IntPtr]$w.Current.NativeWindowHandle
            $key = "uia:$h"
            if ($handled.ContainsKey($key)) { continue }
            $title = $w.Current.Name
            if (-not $title) { continue }
            if ($title -notmatch '(?i)allegro|cadence|router|specctra') { continue }

            # Never walk the canvas tree: decide by title first. Only product
            # dialogs bypass the main-window filter.
            $isProductTitle = ($title -match '(?i)product selection|product choice') -or
                              ($title -match '(?i)^cadence .*allegro')
            if (-not $isProductTitle -and (Test-MainWindow $title)) { continue }

            $ctx = Get-UiaContext $w
            $isProduct = $ctx.automationIds -contains 'productsList'
            # Qt often shows the frame before the widget tree is ready.
            if ($isProductTitle -and -not $isProduct) { continue }

            $rule = Resolve-Rule $Policy $ctx
            if (-not $rule) { $unknownCount++ }
            if ($unknownCount -gt $maxUnknown) {
                $rule = [pscustomobject]@{ id = 'unknown-limit'; action = [pscustomobject]@{ type = 'abort' }; capture = $true }
            }

            $action = $rule.action
            $result = [pscustomobject]@{ text = 'observe'; fatal = $false }
            if (-not $Observe) { $result = Invoke-RuleAction $action $ctx $Policy $RunDir }
            $kind = 'unknown'
            if ($rule) { $kind = $rule.id }

            $capture = ($Policy.defaults.capture -eq 'always')
            if ($rule -and $rule.capture -eq $true) { $capture = $true }
            if (-not $rule -and $Policy.defaults.capture -eq 'unknown') { $capture = $true }
            if ($Observe) { $capture = $true }
            $shot = ''
            if ($capture) {
                $shot = Join-Path $RunDir ("dialog_{0}.png" -f $dialogs.Count)
                if (-not (Save-WindowPng $h $shot)) { $shot = '' }
            }

            $dialogs += [pscustomobject]@{
                time = (Get-Date).ToString('HH:mm:ss.fff')
                kind = $kind
                title = $title
                action = $result.text
                screenshot = $shot
                text = $ctx.text.Substring(0, [Math]::Min(600, $ctx.text.Length))
            }
            Add-Content -LiteralPath (Join-Path $RunDir 'supervisor.log') -Encoding UTF8 `
                -Value ("{0} [{1}] {2} :: {3}" -f (Get-Date).ToString('HH:mm:ss.fff'), $kind, $title, $result.text)
            if (-not $rule) { Add-UnknownRecord $RunDir $ctx $result }

            if ($result.text) { $handled[$key] = $true }
            if ($result.fatal) { $aborted = $true; break }
            if ($Detach -and $kind -match 'product') { $detached = $true; break }
          } catch { continue }
        }
        if ($aborted -or $detached) { break }

        # ---- MFC / Win32 ----
        foreach ($h in [Sup32]::Tops()) {
          try {
            if ([Sup32]::PidOf($h) -ne $proc.Id) { continue }
            if ([Sup32]::Cls($h) -ne '#32770') { continue }
            $key = "win:$h"
            if ($handled.ContainsKey($key)) { continue }

            $ctx = Get-Win32Context $h
            # a #32770 window is a dialog by definition; the router frame is Afx:*
            $rule = Resolve-Rule $Policy $ctx
            if (-not $rule) { $unknownCount++ }
            if ($unknownCount -gt $maxUnknown) {
                $rule = [pscustomobject]@{ id = 'unknown-limit'; action = [pscustomobject]@{ type = 'abort' }; capture = $true }
            }

            $action = $rule.action
            $result = [pscustomobject]@{ text = 'observe'; fatal = $false }
            if (-not $Observe) { $result = Invoke-RuleAction $action $ctx $Policy $RunDir }
            $kind = 'unknown'
            if ($rule) { $kind = $rule.id }

            $capture = ($Policy.defaults.capture -eq 'always')
            if ($rule -and $rule.capture -eq $true) { $capture = $true }
            if (-not $rule -and $Policy.defaults.capture -eq 'unknown') { $capture = $true }
            if ($Observe) { $capture = $true }
            $shot = ''
            if ($capture) {
                $shot = Join-Path $RunDir ("dialog_{0}.png" -f $dialogs.Count)
                if (-not (Save-WindowPng $h $shot)) { $shot = '' }
            }

            $dialogs += [pscustomobject]@{
                time = (Get-Date).ToString('HH:mm:ss.fff')
                kind = $kind
                title = $ctx.title
                action = $result.text
                screenshot = $shot
                text = $ctx.text.Substring(0, [Math]::Min(600, $ctx.text.Length))
            }
            Add-Content -LiteralPath (Join-Path $RunDir 'supervisor.log') -Encoding UTF8 `
                -Value ("{0} [{1}] {2} :: {3}" -f (Get-Date).ToString('HH:mm:ss.fff'), $kind, $ctx.title, $result.text)
            if (-not $rule) { Add-UnknownRecord $RunDir $ctx $result }

            if ($result.text) { $handled[$key] = $true }
            if ($result.fatal) { $aborted = $true; break }
            if ($Detach -and $kind -match 'product') { $detached = $true; break }
          } catch { continue }
        }
        if ($aborted -or $detached) { break }

        if ($Sentinel -and (Test-Path -LiteralPath $Sentinel)) {
            Start-Sleep -Seconds 1
            $status = 'sentinel'
            break
        }
        Start-Sleep -Milliseconds $PollMs
    }

    if (-not $proc.HasExited -and -not $detached) {
        try { [void]$proc.CloseMainWindow() } catch {}
        if (-not $proc.WaitForExit(5000)) { try { $proc.Kill() } catch {} }
    }
    $elapsed = [math]::Round(((Get-Date) - $t0).TotalSeconds, 2)
    $exitCode = $null
    try { $exitCode = $proc.ExitCode } catch {}
    if ($aborted) { $status = 'fatal_dialog' }
    if ($detached) { $status = 'detached' }

    return [pscustomobject]@{
        status = $status
        exit_code = $exitCode
        elapsed_s = $elapsed
        dialogs = $dialogs
        sentinel = [bool]($Sentinel -and (Test-Path -LiteralPath $Sentinel))
    }
}
