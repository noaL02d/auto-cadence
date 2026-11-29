param()

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$target = Join-Path $root "resources\vision\model\ocr"
New-Item -ItemType Directory -Force -Path $target | Out-Null

$assets = @(
    @{
        Name = "det.onnx"
        Url = "https://raw.githubusercontent.com/MaaXYZ/MaaCommonAssets/main/OCR/ppocr_v4/zh_cn/det.onnx"
        Hash = "767E663DDED50813DCA0ABC9A49859E345E0F74A48B387661188F096A9211D74"
    },
    @{
        Name = "rec.onnx"
        Url = "https://raw.githubusercontent.com/MaaXYZ/MaaCommonAssets/main/OCR/ppocr_v4/en_us/rec.onnx"
        Hash = "AF88197AE6AB9F391E59F3F26AD8A6851C1CBBEBB91D37834FB7BC21F779A8D7"
    },
    @{
        Name = "keys.txt"
        Url = "https://raw.githubusercontent.com/MaaXYZ/MaaCommonAssets/main/OCR/ppocr_v4/en_us/keys.txt"
        Hash = "5662DF9D2D03F0E8CA0D3B0649D6ACBAB904B6A14B3D3521463C71C37C668CE3"
    }
)

foreach ($asset in $assets) {
    $path = Join-Path $target $asset.Name
    $valid = $false
    if (Test-Path -LiteralPath $path) {
        $valid = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -eq $asset.Hash
    }
    if (-not $valid) {
        Write-Host "Downloading $($asset.Name)"
        Invoke-WebRequest -Uri $asset.Url -OutFile $path
    }
    $actual = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
    if ($actual -ne $asset.Hash) {
        throw "Hash mismatch for $($asset.Name): $actual"
    }
}

Write-Host "OCR models ready: $target"
