param(
    [switch]$SampleRuns
)

$ErrorActionPreference = 'Continue'
$cadence = Split-Path $PSScriptRoot -Parent
$install = 'D:\software\Cadence\SPB_25.1'
$bin = Join-Path $install 'tools\bin'
$runs = Join-Path $cadence 'evidence\runs'
$helpRoot = Join-Path $runs 'cli-help'
$sampleRoot = Join-Path $runs 'cli-sample'
New-Item -ItemType Directory -Force -Path $helpRoot, $sampleRoot | Out-Null

$guiTools = @(
    'allegro.exe','apd.exe','cdnsip.exe','qapd.exe','qcdnsip.exe','specctra.exe',
    'pspice.exe','pspiceaa.exe','Capture.exe','orcadx.exe','orcad.exe','aurora.exe',
    'SystemSI.exe','SystemPI.exe','SystemTI.exe','TopWb.exe','modelsim.exe','pcb3d.exe',
    'dbdoctor_ui.exe','pad_designer.exe','padstack_editor.exe','libcreator.exe',
    'allegro_free_viewer.exe','allegro_free_viewer_classic.exe','ModelEd.exe','modelintegrity.exe',
    '3DVU.exe','sigwave.exe','PSpiceExplorerSrvr.exe','EDMFlowManagerJRE.exe'
)

function Resolve-Tool([string]$name) {
    foreach ($p in @(
        (Join-Path $bin $name),
        (Join-Path $bin ('32bit\' + $name)),
        (Join-Path $install ('tools\lcclient\bin\' + $name))
    )) {
        if (Test-Path -LiteralPath $p) { return $p }
    }
    return $null
}

function Invoke-Captured {
    param(
        [string]$Exe,
        [string[]]$Arguments,
        [string]$WorkDir,
        [int]$TimeoutSec = 20
    )
    New-Item -ItemType Directory -Force -Path $WorkDir | Out-Null
    $out = Join-Path $WorkDir 'stdout.txt'
    $err = Join-Path $WorkDir 'stderr.txt'
    $sw = [Diagnostics.Stopwatch]::StartNew()
    try {
        $p = Start-Process -FilePath $Exe -ArgumentList $Arguments -WorkingDirectory $WorkDir `
            -PassThru -WindowStyle Hidden -RedirectStandardOutput $out -RedirectStandardError $err
        $finished = $p.WaitForExit($TimeoutSec * 1000)
        if (-not $finished) { try { $p.Kill() } catch {} }
        $sw.Stop()
        $code = if ($finished) { $p.ExitCode } else { $null }
        return [pscustomobject]@{
            finished = $finished
            exit_code = $code
            seconds = [math]::Round($sw.Elapsed.TotalSeconds, 2)
            stdout = $out
            stderr = $err
            stdout_bytes = if (Test-Path $out) { (Get-Item $out).Length } else { 0 }
            stderr_bytes = if (Test-Path $err) { (Get-Item $err).Length } else { 0 }
        }
    } catch {
        $sw.Stop()
        return [pscustomobject]@{
            finished = $false; exit_code = $null; seconds = [math]::Round($sw.Elapsed.TotalSeconds, 2)
            stdout = $out; stderr = $err; stdout_bytes = 0; stderr_bytes = 0; error = $_.Exception.Message
        }
    }
}

if (-not $SampleRuns) {
    $rows = @()
    $catalog = Import-Csv (Join-Path $cadence 'catalog\cli-tools.csv')
    foreach ($row in $catalog) {
        $name = $row.tool
        $exe = Resolve-Tool $name
        $safe = ($name -replace '[^A-Za-z0-9_.-]', '_')
        $wd = Join-Path $helpRoot $safe
        if (-not $exe) {
            $rows += [pscustomobject]@{
                tool = $name; status = 'documentation-only'; exit_code = $null; seconds = 0
                stdout_bytes = 0; stderr_bytes = 0; note = 'batchhelp 主题没有对应可执行文件'
            }
            continue
        }
        if ($guiTools -contains $name) {
            $rows += [pscustomobject]@{
                tool = $name; status = 'gui-skip'; exit_code = $null; seconds = 0
                stdout_bytes = 0; stderr_bytes = 0; note = 'GUI/启动器由 CUA 冒烟覆盖'
            }
            continue
        }
        $r = Invoke-Captured -Exe $exe -Arguments @('-h') -WorkDir $wd -TimeoutSec 12
        $status = if ($r.finished -and ($r.stdout_bytes + $r.stderr_bytes) -gt 0) { 'help-captured' } elseif ($r.finished) { 'help-empty' } else { 'timeout' }
        $rows += [pscustomobject]@{
            tool = $name; status = $status; exit_code = $r.exit_code; seconds = $r.seconds
            stdout_bytes = $r.stdout_bytes; stderr_bytes = $r.stderr_bytes
            note = if ($r.error) { $r.error } else { '' }
        }
    }
    $rows | Export-Csv -NoTypeInformation -Encoding UTF8 (Join-Path $helpRoot 'summary.csv')
    $rows | Format-Table -AutoSize | Out-String -Width 220 | Write-Output
    exit 0
}

# Representative sample runs on a copy. Never point these at the installed sample.
$src = Join-Path $cadence 'lab\_shared\samples\cds_routed_25.1.brd'
Copy-Item -LiteralPath $src -Destination (Join-Path $sampleRoot 'design.brd') -Force
@(
    'DEVICE_TYPE = GERBER_RS274X',
    'OUTPUT_UNITS = INCH'
) | Set-Content -LiteralPath (Join-Path $sampleRoot 'art_param.txt') -Encoding ASCII

$cases = @(
    @{ id='dbstat'; exe='dbstat.exe'; args=@('-v','-e','design.brd'); expect=@() },
    @{ id='report-sum'; exe='report.exe'; args=@('-v','sum','design.brd','summary.txt'); expect=@('summary.txt') },
    @{ id='report-drc'; exe='report.exe'; args=@('-v','drc','design.brd','drc.txt'); expect=@('drc.txt') },
    @{ id='report-bom'; exe='report.exe'; args=@('-v','bom','design.brd','bom.txt'); expect=@('bom.txt') },
    @{ id='report-net'; exe='report.exe'; args=@('-v','net','design.brd','net.txt'); expect=@('net.txt') },
    @{ id='report-xsec'; exe='report.exe'; args=@('-v','x-section','design.brd','xsection.txt'); expect=@('xsection.txt') },
    @{ id='report-eln'; exe='report.exe'; args=@('-v','eln','design.brd','length.txt'); expect=@('length.txt') },
    @{ id='report-ucn'; exe='report.exe'; args=@('-v','ucn','design.brd','unconnected.txt'); expect=@('unconnected.txt') },
    @{ id='extracta'; exe='extracta.exe'; args=@('-X','-q','design.brd'); expect=@('design.xml') },
    @{ id='ipc2581'; exe='ipc2581_out.exe'; args=@('-l','-b','-d','-n','-p','-k','-O','-I','-S','-o','design_ipc2581.xml','design.brd'); expect=@('design_ipc2581.xml') },
    @{ id='ipc356'; exe='ipc356_out.exe'; args=@('design.brd','design'); expect=@('design.ipc') },
    @{ id='artwork'; exe='artwork.exe'; args=@('design.brd'); expect=@('photoplot.log') },
    @{ id='nctape'; exe='nctape.exe'; args=@('design.brd'); expect=@('*.drl') },
    @{ id='pdf'; exe='pdf_out.exe'; args=@('design.brd','-o','design','-r'); expect=@('design.pdf') },
    @{ id='idx'; exe='idx_out.exe'; args=@('design.brd','-o','design'); expect=@('design.idx') },
    @{ id='techfile'; exe='techfile.exe'; args=@('-w','design.brd','design.tcfx'); expect=@('design.tcfx') },
    @{ id='brd2dml'; exe='brd2dml.exe'; args=@('design.brd'); expect=@('design.dml') },
    @{ id='dbdoctor-check'; exe='dbdoctor.exe'; args=@('-check_only','-no_backup','design.brd'); expect=@() },
    @{ id='uprev'; exe='allegro_uprev.exe'; args=@('design.brd','design_up.brd'); expect=@('design_up.brd') }
)

$results = @()
foreach ($c in $cases) {
    $exe = Resolve-Tool $c.exe
    $wd = Join-Path $runs ('cli-' + $c.id)
    New-Item -ItemType Directory -Force -Path $wd | Out-Null
    Copy-Item -LiteralPath (Join-Path $sampleRoot 'design.brd') -Destination (Join-Path $wd 'design.brd') -Force
    Copy-Item -LiteralPath (Join-Path $sampleRoot 'art_param.txt') -Destination (Join-Path $wd 'art_param.txt') -Force
    $r = Invoke-Captured -Exe $exe -Arguments $c.args -WorkDir $wd -TimeoutSec 180
    $found = @()
    foreach ($pat in $c.expect) {
        $found += @(Get-ChildItem -LiteralPath $wd -Filter $pat -ErrorAction SilentlyContinue | ForEach-Object { $_.Name })
    }
    $requiredOk = ($c.expect.Count -eq 0) -or ($found.Count -ge $c.expect.Count)
    $status = if ($r.finished -and $requiredOk) { 'verified' } elseif ($r.finished) { 'partial' } else { 'blocked-timeout' }
    $results += [pscustomobject]@{
        case = $c.id; tool = $c.exe; status = $status; exit_code = $r.exit_code
        seconds = $r.seconds; expected = ($c.expect -join ';'); found = ($found -join ';')
        stdout_bytes = $r.stdout_bytes; stderr_bytes = $r.stderr_bytes; workdir = $wd
    }
}
$results | Export-Csv -NoTypeInformation -Encoding UTF8 (Join-Path $runs 'cli-sample-summary.csv')
$results | Format-Table -AutoSize | Out-String -Width 240 | Write-Output
