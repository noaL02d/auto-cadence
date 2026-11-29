param(
    [string]$OutDir = 'D:\cdx_gui_out',
    [string]$Preload = '',
    [switch]$Autorun
)

if (-not $Preload -and $env:CDX_GUI_FILES) { $Preload = $env:CDX_GUI_FILES }
if (-not $Autorun -and $env:CDX_GUI_AUTORUN -eq '1') { $Autorun = $true }
$preloadTxt = 'D:\cdx_gui_out\preload.txt'
if (-not $Preload -and (Test-Path -LiteralPath $preloadTxt)) {
    $Preload = (Get-Content -Raw -LiteralPath $preloadTxt).Trim()
}
$autorunFlag = 'D:\cdx_gui_out\autorun.flag'
if (-not $Autorun -and (Test-Path -LiteralPath $autorunFlag)) {
    if ((Get-Content -Raw -LiteralPath $autorunFlag).Trim() -eq '1') { $Autorun = $true }
}
# Allegro X toolbox — drag files, tick capabilities, run.
# Requires STA; relaunch if needed.
if ([Threading.Thread]::CurrentThread.ApartmentState -ne 'STA') {
    Start-Process powershell -ArgumentList @(
        '-NoProfile', '-ExecutionPolicy', 'Bypass', '-STA',
        '-File', "`"$PSCommandPath`"", '-OutDir', "`"$OutDir`""
    )
    exit
}

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()

$here = $PSScriptRoot
$taskFile = Join-Path $here 'tasks.json'
$script:Tasks = (Get-Content -Raw -Encoding UTF8 -LiteralPath $taskFile | ConvertFrom-Json).tasks
$script:Files = New-Object System.Collections.ArrayList
$script:CurrentProc = $null
$script:Cancel = $false
$script:Results = @()

# ---------------- helpers ----------------
function Add-Files([string[]]$paths) {
    foreach ($p in $paths) {
        if (-not (Test-Path -LiteralPath $p)) { continue }
        $ext = [IO.Path]::GetExtension($p).ToLower()
        if ($ext -notin @('.brd', '.dsn', '.mcm', '.sip')) { continue }
        if (-not ($script:Files -contains $p)) { [void]$script:Files.Add($p) }
    }
    Update-FileList
}

function Update-FileList() {
    $fileList = $script:fileList
    $lblFiles = $script:lblFiles
    $fileList.BeginUpdate()
    $fileList.Items.Clear()
    foreach ($f in $script:Files) { [void]$fileList.Items.Add($f) }
    $fileList.EndUpdate()
    $lblFiles.Text = "文件 ($($script:Files.Count))"
    Update-Status
}

function Get-CheckedTasks() {
    $taskTree = $script:taskTree
    $out = @()
    foreach ($n in $taskTree.Nodes) {
        foreach ($c in $n.Nodes) {
            if ($c.Checked -and $c.Tag) { $out += $c.Tag }
        }
    }
    return $out
}

function Update-Status() {
    $statusLabel = $script:statusLabel
    $n = (Get-CheckedTasks).Count
    $outNow = $OutDir
    if ($script:txtOut) { $outNow = $script:txtOut.Text }
    $statusLabel.Text = "文件 $($script:Files.Count) 个 · 任务 $n 个 · 输出 $outNow"
}

function Append-Log([string]$text) {
    if (-not $text) { return }
    $logBox = $script:logBox
    $logBox.AppendText($text + "`r`n")
    $logBox.SelectionStart = $logBox.TextLength
    $logBox.ScrollToCaret()
    [System.Windows.Forms.Application]::DoEvents()
}

function Read-Tail([string]$path, [ref]$offset) {
    if (-not (Test-Path -LiteralPath $path)) { return '' }
    try {
        $fs = [IO.File]::Open($path, 'Open', 'Read', 'ReadWrite')
        if ($fs.Length -le $offset.Value) { $fs.Close(); return '' }
        [void]$fs.Seek($offset.Value, 'Begin')
        $sr = New-Object IO.StreamReader($fs)
        $txt = $sr.ReadToEnd()
        $offset.Value = $fs.Position
        $sr.Close(); $fs.Close()
        return $txt
    } catch { return '' }
}

function Run-Queue() {
    $logBox = $script:logBox
    $btnRun = $script:btnRun
    $btnCancel = $script:btnCancel
    $progress = $script:progress
    $txtOut = $script:txtOut
    $tasks = @(Get-CheckedTasks)
    if ($script:Files.Count -eq 0) { [void][Windows.Forms.MessageBox]::Show('先拖入或选择文件。'); return }
    if ($tasks.Count -eq 0) { [void][Windows.Forms.MessageBox]::Show('至少勾选一个任务。'); return }

    $script:Cancel = $false
    $script:Results = @()
    $btnRun.Enabled = $false
    $btnCancel.Enabled = $true
    $total = $script:Files.Count * $tasks.Count
    $done = 0
    $progress.Maximum = [Math]::Max($total, 1)
    $progress.Value = 0
    $outRoot = $txtOut.Text

    foreach ($taskId in $tasks) {
        $task = $script:Tasks | Where-Object { $_.id -eq $taskId } | Select-Object -First 1
        foreach ($file in @($script:Files)) {
            if ($script:Cancel) { break }
            $done++
            Append-Log ("")
            Append-Log ("=== [{0}/{1}] {2} :: {3}" -f $done, $total, [IO.Path]::GetFileName($file), $task.label)

            $tmp = Join-Path $env:TEMP 'cdx_gui'
            New-Item -ItemType Directory -Force -Path $tmp | Out-Null
            $outLog = Join-Path $tmp 'stdout.txt'
            $errLog = Join-Path $tmp 'stderr.txt'
            foreach ($f in @($outLog, $errLog)) { if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f -Force -ErrorAction SilentlyContinue } }

            $argStr = '-NoProfile -ExecutionPolicy Bypass -File "{0}" -InputFile "{1}" -Task {2} -OutDir "{3}"' -f `
                (Join-Path $here 'run_one.ps1'), $file, $taskId, $outRoot
            $script:CurrentProc = Start-Process -FilePath 'powershell.exe' -ArgumentList $argStr -PassThru -WindowStyle Hidden `
                -RedirectStandardOutput $outLog -RedirectStandardError $errLog

            $offOut = [ref]0; $offErr = [ref]0
            while (-not $script:CurrentProc.HasExited) {
                if ($script:Cancel) { try { $script:CurrentProc.Kill() } catch {}; break }
                $chunk = Read-Tail $outLog $offOut
                if ($chunk) { Append-Log $chunk.TrimEnd() }
                $echunk = Read-Tail $errLog $offErr
                if ($echunk) { Append-Log ("[stderr] " + $echunk.TrimEnd()) }
                [System.Windows.Forms.Application]::DoEvents()
                Start-Sleep -Milliseconds 150
            }
            $chunk = Read-Tail $outLog $offOut
            if ($chunk) { Append-Log $chunk.TrimEnd() }

            $txt = if (Test-Path -LiteralPath $outLog) { Get-Content -Raw -LiteralPath $outLog } else { '' }
$m = $null
            if ($txt) { $m = [regex]::Match($txt, 'RESULT (\{.*\})') }
            if ($m -and $m.Success) {
                try {
                    $r = $m.Groups[1].Value | ConvertFrom-Json
                    $script:Results += $r
                    Append-Log ("-> {0} ({1}s)" -f $r.status, $r.seconds)
                } catch { Append-Log '-> result parse failed' }
            }
            $progress.Value = [Math]::Min($done, $progress.Maximum)
            Update-Status
        }
        if ($script:Cancel) { break }
    }

    $ok = @($script:Results | Where-Object { $_.status -eq 'ok' }).Count
    $bad = @($script:Results | Where-Object { $_.status -ne 'ok' }).Count
    Append-Log ""
    Append-Log ("=== 完成：成功 {0}，其他 {1}，用时见上方日志" -f $ok, $bad)
    $btnRun.Enabled = $true
    $btnCancel.Enabled = $false
    $script:CurrentProc = $null
}

# ---------------- form ----------------
$form = New-Object System.Windows.Forms.Form
$form.Text = 'Allegro X Toolbox'
$form.Size = New-Object System.Drawing.Size(1280, 900)
$form.MinimumSize = New-Object System.Drawing.Size(900, 600)
$form.StartPosition = 'CenterScreen'
$form.AllowDrop = $true

$grid = New-Object System.Windows.Forms.TableLayoutPanel
$grid.Dock = 'Fill'
$grid.RowCount = 4
$grid.ColumnCount = 1
[void]$grid.RowStyles.Add((New-Object System.Windows.Forms.RowStyle([Windows.Forms.SizeType]::Absolute, 46)))
[void]$grid.RowStyles.Add((New-Object System.Windows.Forms.RowStyle([Windows.Forms.SizeType]::Percent, 58)))
[void]$grid.RowStyles.Add((New-Object System.Windows.Forms.RowStyle([Windows.Forms.SizeType]::Absolute, 44)))
[void]$grid.RowStyles.Add((New-Object System.Windows.Forms.RowStyle([Windows.Forms.SizeType]::Percent, 42)))
$form.Controls.Add($grid)

# top bar
$top = New-Object System.Windows.Forms.FlowLayoutPanel
$top.Dock = 'Fill'
$top.Padding = New-Object System.Windows.Forms.Padding(8, 8, 8, 4)
$btnAdd = New-Object System.Windows.Forms.Button
$btnAdd.Text = '添加文件…'
$btnAdd.Width = 110
$btnClear = New-Object System.Windows.Forms.Button
$btnClear.Text = '清空'
$btnClear.Width = 70
$btnRun = New-Object System.Windows.Forms.Button
$btnRun.Text = '开始'
$btnRun.Width = 90
$btnCancel = New-Object System.Windows.Forms.Button
$btnCancel.Text = '取消'
$btnCancel.Width = 70
$btnCancel.Enabled = $false
$btnOpen = New-Object System.Windows.Forms.Button
$btnOpen.Text = '打开输出目录'
$btnOpen.Width = 120
$script:btnRun = $btnRun
$script:btnCancel = $btnCancel
[void]$top.Controls.AddRange(@($btnAdd, $btnClear, $btnRun, $btnCancel, $btnOpen))
$grid.Controls.Add($top, 0, 0)

# middle: files | tasks
$split = New-Object System.Windows.Forms.SplitContainer
$split.Dock = 'Fill'
$split.FixedPanel = 'Panel1'
$grid.Controls.Add($split, 0, 1)

$leftPanel = New-Object System.Windows.Forms.Panel
$leftPanel.Dock = 'Fill'
$lblFiles = New-Object System.Windows.Forms.Label
$lblFiles.Text = '文件 (0)'
$lblFiles.Dock = 'Top'
$lblFiles.Height = 22
$lblFiles.Padding = New-Object System.Windows.Forms.Padding(6, 4, 0, 0)
$script:lblFiles = $lblFiles
$fileList = New-Object System.Windows.Forms.ListBox
$fileList.Dock = 'Fill'
$fileList.AllowDrop = $true
$fileList.SelectionMode = 'MultiExtended'
$script:fileList = $fileList
$leftPanel.Controls.Add($fileList)
$leftPanel.Controls.Add($lblFiles)
$split.Panel1.Controls.Add($leftPanel)

$rightPanel = New-Object System.Windows.Forms.Panel
$rightPanel.Dock = 'Fill'
$lblTasks = New-Object System.Windows.Forms.Label
$lblTasks.Text = '能力（勾选要执行的任务）'
$lblTasks.Dock = 'Top'
$lblTasks.Height = 22
$lblTasks.Padding = New-Object System.Windows.Forms.Padding(6, 4, 0, 0)
$taskTree = New-Object System.Windows.Forms.TreeView
$taskTree.Dock = 'Fill'
$taskTree.CheckBoxes = $true
$taskTree.ShowLines = $true
$taskTree.ShowPlusMinus = $true
$script:taskTree = $taskTree
$rightPanel.Controls.Add($taskTree)
$rightPanel.Controls.Add($lblTasks)
$split.Panel2.Controls.Add($rightPanel)

# output row
$outPanel = New-Object System.Windows.Forms.FlowLayoutPanel
$outPanel.Dock = 'Fill'
$outPanel.Padding = New-Object System.Windows.Forms.Padding(8, 6, 8, 4)
$lblOut = New-Object System.Windows.Forms.Label
$lblOut.Text = '输出目录：'
$lblOut.AutoSize = $true
$lblOut.Padding = New-Object System.Windows.Forms.Padding(0, 6, 0, 0)
$txtOut = New-Object System.Windows.Forms.TextBox
$txtOut.Text = $OutDir
$txtOut.Width = 640
$script:txtOut = $txtOut
$btnBrowse = New-Object System.Windows.Forms.Button
$btnBrowse.Text = '浏览…'
$btnBrowse.Width = 80
[void]$outPanel.Controls.AddRange(@($lblOut, $txtOut, $btnBrowse))
$grid.Controls.Add($outPanel, 0, 2)

# log
$logPanel = New-Object System.Windows.Forms.Panel
$logPanel.Dock = 'Fill'
$logBox = New-Object System.Windows.Forms.TextBox
$logBox.Dock = 'Fill'
$logBox.Multiline = $true
$logBox.ScrollBars = 'Vertical'
$logBox.ReadOnly = $true
$logBox.Font = New-Object System.Drawing.Font('Consolas', 9)
$script:logBox = $logBox
$progress = New-Object System.Windows.Forms.ProgressBar
$progress.Dock = 'Bottom'
$progress.Height = 16
$script:progress = $progress
$statusLabel = New-Object System.Windows.Forms.Label
$statusLabel.Dock = 'Bottom'
$statusLabel.Height = 22
$statusLabel.Padding = New-Object System.Windows.Forms.Padding(6, 3, 0, 0)
$script:statusLabel = $statusLabel
$logPanel.Controls.Add($logBox)
$logPanel.Controls.Add($progress)
$logPanel.Controls.Add($statusLabel)
$grid.Controls.Add($logPanel, 0, 3)

# populate tasks
$groups = @()
foreach ($t in $script:Tasks) { if ($groups -notcontains $t.group) { $groups += $t.group } }
$tip = New-Object System.Windows.Forms.ToolTip
foreach ($g in $groups) {
    $gn = New-Object System.Windows.Forms.TreeNode($g)
    $gn.Checked = $false
    foreach ($t in ($script:Tasks | Where-Object { $_.group -eq $g })) {
        $cn = New-Object System.Windows.Forms.TreeNode($t.label)
        $cn.Tag = $t.id
        $cn.Checked = ($t.id -eq 'editor_info')
        $cn.ToolTipText = $t.desc
        [void]$gn.Nodes.Add($cn)
    }
    [void]$taskTree.Nodes.Add($gn)
}
$taskTree.ExpandAll()

# ---------------- events ----------------
$btnAdd.Add_Click({
    $dlg = New-Object System.Windows.Forms.OpenFileDialog
    $dlg.Multiselect = $true
    $dlg.Filter = 'Allegro 设计 (*.brd;*.dsn;*.mcm;*.sip)|*.brd;*.dsn;*.mcm;*.sip|所有文件 (*.*)|*.*'
    if ($dlg.ShowDialog() -eq 'OK') { Add-Files $dlg.FileNames }
})
$btnClear.Add_Click({ $script:Files.Clear(); Update-FileList })
$btnRun.Add_Click({ Run-Queue })
$btnCancel.Add_Click({ $script:Cancel = $true })
$btnOpen.Add_Click({ Start-Process explorer.exe -ArgumentList "`"$($txtOut.Text)`"" })
$btnBrowse.Add_Click({
    $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
    $dlg.SelectedPath = $txtOut.Text
    if ($dlg.ShowDialog() -eq 'OK') { $txtOut.Text = $dlg.SelectedPath; $script:OutDir = $dlg.SelectedPath; Update-Status }
})

$taskTree.Add_AfterCheck({
    param($s, $e)
    if ($e.Node.Nodes.Count -gt 0) {
        foreach ($c in $e.Node.Nodes) { $c.Checked = $e.Node.Checked }
    }
    Update-Status
})

$dropHandler = {
    param($s, $e)
    if ($e.Data.GetDataPresent([Windows.Forms.DataFormats]::FileDrop)) {
        Add-Files ([string[]]$e.Data.GetData([Windows.Forms.DataFormats]::FileDrop))
        $e.Effect = 'Copy'
    }
}
$fileList.Add_DragEnter({ param($s, $e) if ($e.Data.GetDataPresent([Windows.Forms.DataFormats]::FileDrop)) { $e.Effect = 'Copy' } })
$fileList.Add_DragDrop($dropHandler)
$form.Add_DragEnter({ param($s, $e) if ($e.Data.GetDataPresent([Windows.Forms.DataFormats]::FileDrop)) { $e.Effect = 'Copy' } })
$form.Add_DragDrop($dropHandler)

Update-Status
Append-Log '把 .brd/.dsn 拖进左侧；右侧勾选能力；点“开始”。'
Append-Log '提示：CLI 任务不开 GUI，秒级完成；编辑器任务会自动应答产品选择框。'

$form.Add_Shown({
    $split.Panel1MinSize = 300
    $split.Panel2MinSize = 480
    $split.SplitterDistance = 420
    if ($Preload) {
        Add-Files ($Preload -split '\|')
        Append-Log ("preload: files={0} items={1} label='{2}'" -f $script:Files.Count, $script:fileList.Items.Count, $script:lblFiles.Text)
    }
    if ($Autorun) { $form.BeginInvoke([Action]{ Run-Queue }) | Out-Null }
})

[void]$form.ShowDialog()
