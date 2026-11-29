param(
    [string]$Title = 'Allegro PCB Router Version 25.1 Product Selection',
    [string]$ItemPrefix = 'Allegro PCB Router 6U',
    [switch]$ListOnly,
    [switch]$DumpAll
)

# Drives the MFC product-selection dialog with Win32 messages (no coordinates).
# UIA only exposes the list as a ListBox shell, so we use LB_* messages directly.

Add-Type -AssemblyName System.Windows.Forms
Add-Type @"
using System;
using System.Text;
using System.Collections.Generic;
using System.Runtime.InteropServices;

public class Dlg32 {
    public delegate bool EnumProc(IntPtr hWnd, IntPtr lParam);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr FindWindow(string cls, string title);

    [DllImport("user32.dll")]
    public static extern bool EnumChildWindows(IntPtr parent, EnumProc cb, IntPtr lParam);

    [DllImport("user32.dll")]
    public static extern bool EnumWindows(EnumProc cb, IntPtr lParam);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int GetClassName(IntPtr h, StringBuilder sb, int max);

    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern int GetWindowText(IntPtr h, StringBuilder sb, int max);

    [DllImport("user32.dll", EntryPoint = "SendMessageA", CharSet = CharSet.Ansi)]
    public static extern IntPtr SendMessageStr(IntPtr h, int msg, IntPtr w, string l);

    [DllImport("user32.dll")]
    public static extern IntPtr SendMessage(IntPtr h, int msg, IntPtr w, IntPtr l);

    [DllImport("user32.dll", EntryPoint = "SendMessageA", CharSet = CharSet.Ansi)]
    public static extern IntPtr SendMessageBuf(IntPtr h, int msg, IntPtr w, StringBuilder l);

    public static List<IntPtr> Children(IntPtr parent) {
        var list = new List<IntPtr>();
        EnumChildWindows(parent, (h, l) => { list.Add(h); return true; }, IntPtr.Zero);
        return list;
    }

    public static List<IntPtr> TopLevel() {
        var list = new List<IntPtr>();
        EnumWindows((h, l) => { list.Add(h); return true; }, IntPtr.Zero);
        return list;
    }

    public static string ClassOf(IntPtr h) {
        var sb = new StringBuilder(256);
        GetClassName(h, sb, sb.Capacity);
        return sb.ToString();
    }

    public static string TextOf(IntPtr h) {
        var sb = new StringBuilder(512);
        GetWindowText(h, sb, sb.Capacity);
        return sb.ToString();
    }

    // The dialog is a child of the router frame, so plain FindWindow misses it.
    public static IntPtr FindDialog(string title) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, l) => {
            if (ClassOf(h) == "#32770" && TextOf(h).IndexOf(title, StringComparison.OrdinalIgnoreCase) >= 0) {
                found = h; return false;
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }
}
"@

if ($DumpAll) {
    $tops = [Dlg32]::TopLevel()
    foreach ($t in $tops) {
        "TOP {0} | {1}" -f [Dlg32]::ClassOf($t), [Dlg32]::TextOf($t)
        foreach ($k in [Dlg32]::Children($t)) {
            "  CHILD {0} | {1}" -f [Dlg32]::ClassOf($k), [Dlg32]::TextOf($k)
        }
    }
    return
}

$dlg = [Dlg32]::FindDialog($Title)
if ($dlg -eq [IntPtr]::Zero) { throw "dialog not found: $Title" }

$kids = [Dlg32]::Children($dlg)
if ($ListOnly) {
    foreach ($h in $kids) {
        "{0} | {1} | {2}" -f $h, [Dlg32]::ClassOf($h), [Dlg32]::TextOf($h)
    }
    return
}

$LB_FINDSTRING = 0x018F
$LB_SETCURSEL  = 0x0186
$LB_GETCOUNT   = 0x018B
$BM_CLICK      = 0x00F5

$list = $kids | Where-Object { [Dlg32]::ClassOf($_) -eq 'ListBox' } | Select-Object -First 1
if (-not $list) { throw 'ListBox not found' }

$count = [int][Dlg32]::SendMessage($list, $LB_GETCOUNT, [IntPtr]::Zero, [IntPtr]::Zero)
"list items: $count"

$idx = [int][Dlg32]::SendMessageStr($list, $LB_FINDSTRING, [IntPtr](-1), $ItemPrefix)
if ($idx -lt 0) { throw "item not found: $ItemPrefix" }
"matched index: $idx"

[void][Dlg32]::SendMessage($list, $LB_SETCURSEL, [IntPtr]$idx, [IntPtr]::Zero)

$btn = $kids | Where-Object {
    $t = [Dlg32]::TextOf($_)
    $t -like 'Select Highlighted*'
} | Select-Object -First 1
if (-not $btn) { throw 'Select button not found' }
"clicking: $([Dlg32]::TextOf($btn))"

[void][Dlg32]::SendMessage($btn, $BM_CLICK, [IntPtr]::Zero, [IntPtr]::Zero)
'clicked'
